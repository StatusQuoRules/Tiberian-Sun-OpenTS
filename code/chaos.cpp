/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "chaos.h"
#include "wavesurvival.h"
#include "kane.h"
#include "dbgprint.h"

#include "_map.h"
#include "taction.h"
#include "trigtype.h"
#include "techno.h"
#include "ccini.h"
#include "_rules.h"
#include "aircraft.h"
#include "anim.h"
#include "animtype.h"
#include "astar.h"
#include "building.h"
#include "builtype.h"
#include "ccrand.h"
#include "cell.h"
#include "data.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "language/language.h"
#include "map.h"
#include "partsys.h"
#include "psystype.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "unit.h"
#include "unittype.h"
#include "vox.h"
#include "warhead.h"

#include "color.hh"

#include <cstring>


namespace {

	/* Visceroids. */
	const int MAX_VISCEROIDS        = 120;                       // array size; live cap is Visc_Cap()
	const int VISC_CAP_NORMAL       = 30;                       // babies + adults alive at once
	const int VISC_CAP_PLUS         = 50;                       // Kanesanity+
	const int VISC_CAP_INSANE       = 80;                       // Insane KANE
	const int SUPER_VISC_THINK_PERIOD = TICKS_PER_SECOND;
	const int SUPER_SPLIT_CHANCE   = 20;
	const int MAX_PENDING           = 24;                       // queued spawns
	const int VISC_SPAWN_DELAY      = 8;                        // frames after the death
	const int MERGE_SEEK_RADIUS     = 6 * CELL_LEPTON;          // babies look this far for a mate
	const int VISC_THINK_PERIOD     = 45;                       // ~3 seconds per visceroid

	/* Grumpy Visceroid: adults that survive a few minutes age into a tougher, gassier form. */
	const int BABY_GROW_MIN         = 2 * TICKS_PER_MINUTE;
	const int BABY_GROW_MAX         = 2 * TICKS_PER_MINUTE + 30 * TICKS_PER_SECOND;
	const int GRUMPY_AGE_MIN        = 3 * TICKS_PER_MINUTE;
	const int GRUMPY_AGE_MAX        = 4 * TICKS_PER_MINUTE;
	const int GRUMPY_FART_MIN       = 10 * TICKS_PER_SECOND;
	const int GRUMPY_FART_MAX       = 15 * TICKS_PER_SECOND;
	const int GRUMPY_FART_RADIUS    = 2 * CELL_LEPTON;
	const int GRUMPY_FART_DAMAGE    = 25;
	const int MAX_GRUMPY            = MAX_VISCEROIDS;

	/* Stampede. */
	const int STAMPEDE_GROUP        = 3;
	const int STAMPEDE_RADIUS       = 5 * CELL_LEPTON;
	const int STAMPEDE_MAX_GROUP    = 12;
	const int STAMPEDE_MSG_COOLDOWN = 45 * TICKS_PER_SECOND;

	/* Meteors. */
	const int METEOR_FIRST_MIN      = 3 * TICKS_PER_MINUTE;
	const int METEOR_FIRST_MAX      = 5 * TICKS_PER_MINUTE;
	const int METEOR_MIN            = 4 * TICKS_PER_MINUTE;
	const int METEOR_MAX            = 7 * TICKS_PER_MINUTE;
	const int METEOR_BASE_CLEARANCE = 5 * CELL_LEPTON;          // never lands this close to a building
	const int METEOR_SEED_DELAY     = 3 * TICKS_PER_SECOND;
	const int MAX_SEEDS             = 8;

	/* Creep. */
	const double CREEP_DELAY_SCALE  = 0.5;                      // grow/spread twice as often
	const int CREEP_SPREAD_CAP      = 60;                       // vanilla 25 spreads per pass

	/* Blossom gas. */
	const int BLOSSOM_INTERVAL      = 20 * TICKS_PER_SECOND;
	const int BLOSSOM_CHANCE        = 12;                       // % per tree per check
	const int BLOSSOM_MAX_PER_PASS  = 2;
	const int BLOSSOM_RADIUS        = 2 * CELL_LEPTON;
	const int BLOSSOM_DAMAGE        = 25;                       // raw, before Gas warhead verses
	const int BLOSSOM_MAX_VICTIMS   = 32;

	/* Ion storms. */
	const int STORM_FIRST_MIN       = 10 * TICKS_PER_MINUTE;
	const int STORM_FIRST_MAX       = 14 * TICKS_PER_MINUTE;
	const int STORM_MIN             = 12 * TICKS_PER_MINUTE;
	const int STORM_MAX             = 18 * TICKS_PER_MINUTE;
	const int STORM_DURATION        = 60 * TICKS_PER_SECOND;
	const int STORM_WARNING         = 30 * TICKS_PER_SECOND;

	/* Tiberium poisoning (V29.5.1): infantry standing still on Tiberium keep taking damage. */
	const int POISON_PERIOD         = 2 * TICKS_PER_SECOND;     // one tick every 2 seconds
	const int POISON_MIN_DAMAGE     = 5;                        // green: ~50s to kill a rifleman
	const int POISON_POWER_DIVISOR  = 5;                        // blue (Power 100): 20 per tick

	/* Kanesanity+ (V30): the all-out preset. */
	const int PLUS_METEOR_FIRST_MIN = 90 * TICKS_PER_SECOND;
	const int PLUS_METEOR_FIRST_MAX = 3 * TICKS_PER_MINUTE;
	const int PLUS_METEOR_MIN       = 2 * TICKS_PER_MINUTE;
	const int PLUS_METEOR_MAX       = 3 * TICKS_PER_MINUTE + 30 * TICKS_PER_SECOND;
	const int PLUS_STORM_FIRST_MIN  = 6 * TICKS_PER_MINUTE;
	const int PLUS_STORM_FIRST_MAX  = 8 * TICKS_PER_MINUTE;
	const int PLUS_STORM_MIN        = 7 * TICKS_PER_MINUTE;
	const int PLUS_STORM_MAX        = 10 * TICKS_PER_MINUTE;
	const int PLUS_STORM_DURATION   = 75 * TICKS_PER_SECOND;
	const int PLUS_BLOSSOM_CHANCE   = 25;
	const int PLUS_BLOSSOM_MAX      = 4;
	const double PLUS_CREEP_DELAY_SCALE = 0.35;
	const int PLUS_CREEP_SPREAD_CAP = 90;
	const int PLUS_STAMPEDE_GROUP   = 2;
	const int SPLIT_CHANCE          = 7;                        // % per ~3s think while feeding: ~every 45s
	const int SPLIT_EAT_LEVELS      = 3;                        // Tiberium eaten per split

	/* Insane KANE (V32): beyond Kanesanity+. */
	const int INS_METEOR_FIRST_MIN  = 45 * TICKS_PER_SECOND;
	const int INS_METEOR_FIRST_MAX  = 90 * TICKS_PER_SECOND;
	const int INS_METEOR_MIN        = 60 * TICKS_PER_SECOND;
	const int INS_METEOR_MAX        = 100 * TICKS_PER_SECOND;
	const int INS_STORM_FIRST_MIN   = 4 * TICKS_PER_MINUTE;
	const int INS_STORM_FIRST_MAX   = 5 * TICKS_PER_MINUTE;
	const int INS_STORM_MIN         = 4 * TICKS_PER_MINUTE;
	const int INS_STORM_MAX         = 6 * TICKS_PER_MINUTE;
	const int INS_STORM_DURATION    = 90 * TICKS_PER_SECOND;
	const int INS_BLOSSOM_CHANCE    = 40;
	const int INS_BLOSSOM_MAX       = 6;
	const double INS_CREEP_DELAY_SCALE = 0.25;
	const int INS_CREEP_SPREAD_CAP  = 120;
	const int INS_SPLIT_CHANCE      = 12;

	/* On-screen message time. The message list counts ~62 ticks a second, not game frames. */
	const int MESSAGE_TICKS_PER_SECOND = 62;

	struct PendingCell { Cell Where; int When; int Tib; };

	PendingCell PendingVisc[MAX_PENDING];
	int PendingViscCount = 0;
	PendingCell PendingSeed[MAX_SEEDS];
	int PendingSeedCount = 0;

	/* Cells whose Tiberium was just destroyed (blue chain reactions, explosions). */
	const int CLEARED_MEMORY = 64;
	const int CLEARED_WINDOW = TICKS_PER_SECOND;       // a death within 1s still counts
	PendingCell Cleared[CLEARED_MEMORY];
	int ClearedNext = 0;

	int BlueBornIds[MAX_VISCEROIDS];
	int BlueBornCount = 0;

	bool Is_Blue_Tiberium(int tib)
	{
		return(tib == TIBERIUM_CRUENTUS || tib == TIBERIUM_VINIFERA || tib == TIBERIUM_ABOREUS);
	}

	bool Was_Recently_Cleared(Cell const & cell)
	{
		for (int i = 0; i < CLEARED_MEMORY; i++) {
			if (Cleared[i].Where == cell && Cleared[i].When <= Frame && Frame - Cleared[i].When <= CLEARED_WINDOW) {
				return(true);
			}
		}
		return(false);
	}

	int Recently_Cleared_Type(Cell const & cell)
	{
		for (int i = 0; i < CLEARED_MEMORY; i++) {
			if (Cleared[i].Where == cell && Cleared[i].When <= Frame && Frame - Cleared[i].When <= CLEARED_WINDOW) {
				return(Cleared[i].Tib);
			}
		}
		return(TIBERIUM_NONE);
	}

	bool Id_Is_Blue_Born(int id)
	{
		for (int i = 0; i < BlueBornCount; i++) {
			if (BlueBornIds[i] == id) {
				return(true);
			}
		}
		return(false);
	}

	void Prune_Blue_Born(void)
	{
		int kept = 0;
		for (int i = 0; i < BlueBornCount; i++) {
			int const id = BlueBornIds[i];
			bool alive = false;
			for (int u = 0; u < Units.Count(); u++) {
				UnitClass * unit = Units[u];
				if (unit != NULL && unit->IsActive && unit->Strength > 0 && unit->Fetch_ID() == id) {
					alive = true;
					break;
				}
			}
			if (alive) {
				BlueBornIds[kept++] = id;
			}
		}
		BlueBornCount = kept;
	}

	void Remember_Blue_Born(UnitClass * visc)
	{
		if (visc == NULL) return;
		int const id = visc->Fetch_ID();
		if (Id_Is_Blue_Born(id)) return;
		if (BlueBornCount >= MAX_VISCEROIDS) {
			Prune_Blue_Born();
		}
		if (BlueBornCount < MAX_VISCEROIDS) {
			BlueBornIds[BlueBornCount++] = id;
		}
	}

	void Apply_Blue_Stats(UnitClass * visc)
	{
		if (visc == NULL || visc->Class == NULL) return;
		if (!Id_Is_Blue_Born(visc->Fetch_ID())) return;
		int cap = visc->Class->MaxStrength * 2;
		if (visc->Strength < cap) {
			visc->Strength = cap;
		}
	}

	bool Standing_On_Blue(UnitClass const * visc)
	{
		if (visc == NULL) return(false);
		Cell cell = visc->Center_Coord().As_Cell();
		if (!Map.In_Radar(cell)) return(false);
		return(Is_Blue_Tiberium(Map[cell].Tiberium_Type_Here()));
	}

	ChaosOptionsType const & Opt(void) { return(Chaos_Options_In_Force()); }
	bool Plus(void) { return(Opt().Plus); }

	/* V31 story campaign safety. */
	const int CAMPAIGN_METEOR_CLEARANCE = 6 * CELL_LEPTON;     // from the player's forces and trigger-tagged objects
	const int CAMPAIGN_VISC_CLEARANCE   = 3 * CELL_LEPTON;     // no visceroid rises this close to a tagged object

	bool Is_Campaign(void) { return(Session.Type == GAME_NORMAL); }

	/* In a story mission an object with a trigger tag is usually a mission objective. */
	bool Is_Protected(TechnoClass const * techno)
	{
		if (!Is_Campaign() || techno == NULL) return(false);
		if (techno->Tag != NULL) return(true);
		if (techno->RTTI == RTTI_INFANTRY) {
			InfantryTypeClass const * type = ((InfantryClass const *)techno)->Class;
			if (type == NULL) return(false);
			/* Civilians are often "protect" objectives; named heroes must survive the story. */
			if (type->IsCivilian) return(true);
			static char const * const heroes[] = {"SLAV", "GHOST", "UMAGON", "OXANNA", "TRATOS", "MUTANT3", "CHAMSPY", "MHIJACK", "WEEDGUY", "CTECH"};
			for (char const * name : heroes) {
				if (stricmp(type->IniName, name) == 0) return(true);
			}
		}
		return(false);
	}

	bool Near_Protected(Coord const & coord, int range, bool include_player)
	{
		if (!Is_Campaign()) return(false);
		for (int i = 0; i < Technos.Count(); i++) {
			TechnoClass * t = Technos[i];
			if (t == NULL || !t->IsActive || t->IsInLimbo || t->Strength <= 0) continue;
			bool const guard = Is_Protected(t) || (include_player && PlayerPtr != NULL && t->House == PlayerPtr);
			if (!guard) continue;
			if (t->Center_Coord().Distance_To(coord) < range) return(true);
		}
		return(false);
	}

	/* Missions that script their own ion storms keep them; random storms stay away. */
	int ScriptedStormsChecked = -1;
	bool ScriptedStorms = false;
	bool Mission_Scripts_Storms(void)
	{
		if (!Is_Campaign()) return(false);
		if (ScriptedStormsChecked != 1) {
			ScriptedStormsChecked = 1;
			ScriptedStorms = false;
			for (int i = 0; i < TriggerTypes.Count() && !ScriptedStorms; i++) {
				TriggerTypeClass * tt = TriggerTypes[i];
				for (TActionClass * a = (tt != NULL) ? tt->FirstAction : NULL; a != NULL; a = a->Next) {
					if (a->Action == TACTION_ION_STORM_START) {
						ScriptedStorms = true;
						break;
					}
				}
			}
			if (ScriptedStorms) DebugString("KANESANE: this mission scripts ion storms; random storms are off.\n");
		}
		return(ScriptedStorms);
	}
	int Tier(void) { return(Opt().Tier()); }
	template<typename T> T By_Tier(T normal, T plus, T insane) { int t = Tier(); return(t >= 3 ? insane : (t == 2 ? plus : normal)); }
	int Visc_Cap(void) { return(Tier() == 4 ? MAX_VISCEROIDS : By_Tier(VISC_CAP_NORMAL, VISC_CAP_PLUS, VISC_CAP_INSANE)); }
	bool On(bool flag) { return(V29ChaosClass::Is_Active() && flag); }

	int LastFrame = -1;
	int NextMeteor = 0;
	int NextStorm = 0;
	int NextBlossom = 0;
	int NextStampedeMessage = 0;

	struct GrumpyWatch { int Id; int Accrued; int Need; int NextFart; int Stage; bool BlueBorn; };  // 0=baby 1=adult 2=grumpy
	GrumpyWatch GrumpyAge[MAX_GRUMPY];
	int GrumpyAgeCount = 0;


	void Message(char const * text)
	{
		Session.Messages.Add_Message(NULL, 0, text, 0, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), MESSAGE_TICKS_PER_SECOND * 10);
	}


	bool Is_Visceroid(UnitClass const * unit)
	{
		return(unit != NULL && unit->Class != NULL && (unit->Class->IsSmallVisceroid || unit->Class->IsLargeVisceroid));
	}


	bool Is_Alive(ObjectClass const * obj)
	{
		return(obj != NULL && obj->IsActive && !obj->IsInLimbo && obj->Strength > 0);
	}


	HouseClass * Visceroid_House(void)
	{
		HousesType type = HouseTypeClass::From_Name("Neutral");
		HouseClass * house = (type != HOUSE_NONE) ? House_From_HousesType(type) : NULL;
		if (house == NULL) {
			type = HouseTypeClass::From_Name("Special");
			house = (type != HOUSE_NONE) ? House_From_HousesType(type) : NULL;
		}
		return(house);
	}


	void Schedule_All(void)
	{
		NextMeteor = Frame + By_Tier(Random_Pick(METEOR_FIRST_MIN, METEOR_FIRST_MAX), Random_Pick(PLUS_METEOR_FIRST_MIN, PLUS_METEOR_FIRST_MAX), Random_Pick(INS_METEOR_FIRST_MIN, INS_METEOR_FIRST_MAX));
		NextStorm = Frame + By_Tier(Random_Pick(STORM_FIRST_MIN, STORM_FIRST_MAX), Random_Pick(PLUS_STORM_FIRST_MIN, PLUS_STORM_FIRST_MAX), Random_Pick(INS_STORM_FIRST_MIN, INS_STORM_FIRST_MAX));
		NextBlossom = Frame + BLOSSOM_INTERVAL;
		NextStampedeMessage = 0;
		PendingViscCount = 0;
		PendingSeedCount = 0;
		GrumpyAgeCount = 0;
		BlueBornCount = 0;
	}


	bool Spawn_Visceroid_At(Cell const & cell, bool blue_born)
	{
		if (V29ChaosClass::Visceroid_Count() >= Visc_Cap()) return(false);
		if (Rule->SmallVisceroid == NULL) return(false);
		HouseClass * house = Visceroid_House();
		if (house == NULL) return(false);

		for (int attempt = -1; attempt < FACING_COUNT; attempt++) {
			Cell where = (attempt < 0) ? cell : Adjacent_Cell(cell, FacingType(attempt));
			if (!Map.In_Radar(where)) continue;
			CellClass * cellptr = &Map[where];
			if (cellptr->Cell_Building() != NULL) continue;
			if (cellptr->Flag.Occupy.Vehicle) continue;
			if (cellptr->Land_Type() == LAND_WATER || cellptr->Land_Type() == LAND_ROCK) continue;
			if (Near_Protected(cellptr->Cell_Coord(), CAMPAIGN_VISC_CLEARANCE, false)) continue;

			UnitClass * visc = new UnitClass(Rule->SmallVisceroid, house);
			if (visc == NULL) return(false);
			ScenarioInit++;
			bool ok = visc->Unlimbo(cellptr->Cell_Coord(), DIR_N);
			ScenarioInit--;
			if (ok) {
				if (blue_born) {
					Remember_Blue_Born(visc);
					Apply_Blue_Stats(visc);
					DebugString("A visceroid was born on blue Tiberium (blue meth).\n");
				}
				KaneQuotesClass::Note_Visceroid();
				return(true);
			}
			delete visc;
		}
		return(false);
	}


	void Visceroid_Seek_Mate(UnitClass * visc)
	{
		if (visc->Locomotion->Is_Moving() || visc->NavCom != NULL || visc->TarCom != NULL) return;

		UnitClass * best = NULL;
		int const radius = Tier() == 4 ? 2 * MERGE_SEEK_RADIUS : MERGE_SEEK_RADIUS;
		int bestdist = radius + 1;
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass * other = Units[i];
			if (other == visc || !Is_Alive(other) || !other->Class->IsSmallVisceroid) continue;
			/* Only the higher numbered baby walks; the other waits to be found. */
			if (other->Fetch_ID() > visc->Fetch_ID()) continue;
			int dist = visc->Distance(other->Center_Coord());
			if (dist < bestdist) {
				bestdist = dist;
				best = other;
			}
		}
		if (best != NULL) {
			visc->Assign_Destination(best);
		}
	}


#if V29_FEATURE_LEVEL >= 1
	void Visceroid_Stampede(UnitClass * visc)
	{
		if (visc->TarCom != NULL) return;

		UnitClass * group[STAMPEDE_MAX_GROUP];
		int count = 0;
		for (int i = 0; i < Units.Count() && count < STAMPEDE_MAX_GROUP; i++) {
			UnitClass * other = Units[i];
			if (!Is_Alive(other) || !other->Class->IsLargeVisceroid) continue;
			if (visc->Distance(other->Center_Coord()) <= STAMPEDE_RADIUS) {
				group[count++] = other;
			}
		}
		int const minimum = Tier() == 4 ? 1 : (Plus() ? PLUS_STAMPEDE_GROUP : STAMPEDE_GROUP);
		if (count < minimum) return;

		BuildingClass * target = NULL;
		int bestdist = 0x7FFFFFFF;
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (!Is_Alive(b) || b->House == NULL || b->House == visc->House) continue;
			if (b->House->Class->IsMultiplayPassive) continue;
			if (b->Class->IsWall || b->Class->IsFirestormWall || b->Class->IsInvisibleInGame) continue;
			if (Is_Protected(b)) continue;      // never charge a mission objective
			int dist = visc->Distance(b->Center_Coord());
			if (dist < bestdist) {
				bestdist = dist;
				target = b;
			}
		}
		if (target == NULL) return;

		for (int i = 0; i < count; i++) {
			UnitClass * member = group[i];
			if (member->TarCom == NULL) {
				member->Assign_Target(target);
				member->Assign_Mission(MISSION_ATTACK);
				member->Commence();
			}
		}

		if (Frame >= NextStampedeMessage) {
			NextStampedeMessage = Frame + STAMPEDE_MSG_COOLDOWN;
			Message(Tier() == 4 ? "Visceroids are hunting bases!" : "Visceroid stampede! A herd is charging a base.");
		}
	}
#endif


#if V29_FEATURE_LEVEL >= 2
	AnimTypeClass const * Find_Anim(char const * name)
	{
		for (int i = 0; i < AnimTypes.Count(); i++) {
			if (stricmp(AnimTypes[i]->IniName, name) == 0) return(AnimTypes[i]);
		}
		return(NULL);
	}


	bool Near_Any_Building(Coord const & coord, int range)
	{
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (!Is_Alive(b)) continue;
			if (b->Center_Coord().Distance_To(coord) < range) return(true);
		}
		return(false);
	}


	void Drop_Meteor(void)
	{
		AnimTypeClass const * large = Find_Anim("METLARGE");
		AnimTypeClass const * small = Find_Anim("METSMALL");
		if (large == NULL && small == NULL) return;
		if (large == NULL) large = small;
		if (small == NULL) small = large;

		for (int tries = 0; tries < 40; tries++) {
			Cell cell = Map.Pick_Random_Location();
			if (!Map.In_Radar(cell)) continue;
			CellClass * cellptr = &Map[cell];
			if (!cellptr->Can_Tiberium_Germinate(NULL)) continue;
			Coord coord(cell);
			coord.Z = Map.Get_Height_GL(coord);
			if (Near_Any_Building(coord, METEOR_BASE_CLEARANCE)) continue;
			if (Near_Protected(coord, CAMPAIGN_METEOR_CLEARANCE, true)) continue;

			new AnimClass(Percent_Chance(By_Tier(33, 50, 66)) ? large : small, coord);
			int extras = By_Tier(Random_Pick(0, 2), Random_Pick(1, 3), Random_Pick(2, 4));
			for (int i = 0; i < extras; i++) {
				Coord extra = coord + Coord(Random_Pick(-384, 384), Random_Pick(-384, 384), 0);
				extra.Z = Map.Get_Height_GL(extra);
				new AnimClass(small, extra);
			}

			Speak(VOX_METEOR_STORM);
			Message("Tiberium meteor impact detected!");

			if (PendingSeedCount < MAX_SEEDS) {
				PendingSeed[PendingSeedCount].Where = cell;
				PendingSeed[PendingSeedCount].When = Frame + METEOR_SEED_DELAY;
				PendingSeed[PendingSeedCount].Tib = TIBERIUM_NONE;
				PendingSeedCount++;
			}
			return;
		}
	}


	void Seed_Tiberium(Cell const & center)
	{
		for (int x = -2; x <= 2; x++) {
			for (int y = -2; y <= 2; y++) {
				if (x * x + y * y > 5) continue;
				Cell cell = center + Cell(x, y);
				if (!Map.In_Radar(cell)) continue;
				CellClass * cellptr = &Map[cell];
				if (cellptr->Place_Tiberium(TIBERIUM_FIRST, Random_Pick(1, 6))) {
					Map.Radar_Background(cell);
				}
			}
		}
	}
#endif


#if V29_FEATURE_LEVEL >= 4
	ParticleSystemTypeClass const * Find_Particle_System(char const * name)
	{
		for (int i = 0; i < ParticleSystemTypes.Count(); i++) {
			if (stricmp(ParticleSystemTypes[i]->Name(), name) == 0) return(ParticleSystemTypes[i]);
		}
		return(NULL);
	}


	void Blossom_Burst(TerrainClass * tree)
	{
		Coord coord = tree->Center_Coord();

		ParticleSystemTypeClass const * sys = Find_Particle_System("BlossomGasSys");
		if (sys != NULL) {
			ParticleSystemClass * psys = new ParticleSystemClass(sys, coord);
			if (psys != NULL) {
				psys->Spawn_Held_Particle(coord, coord);
				for (int i = 0; i < 3; i++) {
					Coord puff = coord + Coord(Random_Pick(-200, 200), Random_Pick(-200, 200), 0);
					puff.Z = Map.Get_Height_GL(puff);
					psys->Spawn_Held_Particle(puff, puff);
				}
			}
		}

		WarheadTypeClass * warhead = WarheadTypeClass::From_Name("Gas");
		if (warhead == NULL) return;

		InfantryClass * victims[BLOSSOM_MAX_VICTIMS];
		int count = 0;
		for (int i = 0; i < Infantry.Count() && count < BLOSSOM_MAX_VICTIMS; i++) {
			InfantryClass * inf = Infantry[i];
			if (!Is_Alive(inf) || !inf->IsDown) continue;
			if (inf->Class->IsTiberiumProof || inf->Has_Ability(ABILITY_TIBERIUM_PROOF)) continue;
			if (Is_Protected(inf)) continue;
			if (inf->Distance(coord) <= BLOSSOM_RADIUS) {
				victims[count++] = inf;
			}
		}
		for (int i = 0; i < count; i++) {
			if (Is_Alive(victims[i])) {
				int damage = BLOSSOM_DAMAGE;
				victims[i]->Take_Damage(damage, 0, warhead, NULL);
			}
		}
	}
#endif

}


namespace {

	UnitTypeClass * Find_Unit_Type(char const * name)
	{
		if (name == NULL) return(NULL);
		for (int i = 0; i < UnitTypes.Count(); i++) {
			UnitTypeClass * type = UnitTypes[i];
			if (type != NULL && stricmp(type->IniName, name) == 0) {
				return(type);
			}
		}
		return(NULL);
	}


	bool Is_Grumpy_Visceroid(UnitClass const * visc)
	{
		return(visc != NULL && visc->Class != NULL && stricmp(visc->Class->IniName, "VISC_GRP") == 0);
	}


	int Visceroid_Stage(UnitClass const * visc)
	{
		if (visc == NULL || visc->Class == NULL) return(-1);
		if (visc->Class->IsSmallVisceroid) return(0);
		if (Is_Grumpy_Visceroid(visc)) return(2);
		if (visc->Class->IsLargeVisceroid) return(1);
		return(-1);
	}


	void Arm_Watch(GrumpyWatch * watch, int stage)
	{
		watch->Stage = stage;
		watch->Accrued = 0;
		if (stage == 0) {
			watch->Need = Random_Pick(BABY_GROW_MIN, BABY_GROW_MAX);
		} else if (stage == 1) {
			watch->Need = Random_Pick(GRUMPY_AGE_MIN, GRUMPY_AGE_MAX);
		} else {
			watch->Need = 0;
			watch->NextFart = Frame + Random_Pick(GRUMPY_FART_MIN, GRUMPY_FART_MAX);
		}
	}


	GrumpyWatch * Watch_Visceroid(UnitClass * visc)
	{
		int const id = visc->Fetch_ID();
		int const stage = Visceroid_Stage(visc);
		if (stage < 0) return(NULL);

		GrumpyWatch * watch = NULL;
		for (int i = 0; i < GrumpyAgeCount; i++) {
			if (GrumpyAge[i].Id == id) {
				watch = &GrumpyAge[i];
				break;
			}
		}
		if (watch == NULL) {
			if (GrumpyAgeCount >= MAX_GRUMPY) {
				/* Forget visceroids that have died so new ones still age (V30 fix). */
				int kept = 0;
				for (int i = 0; i < GrumpyAgeCount; i++) {
					bool alive = false;
					for (int u = 0; u < Units.Count(); u++) {
						UnitClass * unit = Units[u];
						if (unit != NULL && unit->IsActive && unit->Strength > 0 && unit->Fetch_ID() == GrumpyAge[i].Id) {
							alive = true;
							break;
						}
					}
					if (alive) GrumpyAge[kept++] = GrumpyAge[i];
				}
				GrumpyAgeCount = kept;
			}
			if (GrumpyAgeCount >= MAX_GRUMPY) return(NULL);
			watch = &GrumpyAge[GrumpyAgeCount++];
			watch->Id = id;
			watch->BlueBorn = Id_Is_Blue_Born(id);
			Arm_Watch(watch, stage);
			return(watch);
		}

		watch->BlueBorn = watch->BlueBorn || Id_Is_Blue_Born(id);

		/* A merge turns a watched baby into an adult; restart the adult timer from now. */
		if (watch->Stage != stage) {
			Arm_Watch(watch, stage);
			if (watch->BlueBorn) {
				Apply_Blue_Stats(visc);
			}
		}
		return(watch);
	}


	void Morph_Visceroid(UnitClass * visc, UnitTypeClass const * dest)
	{
		if (visc == NULL || dest == NULL || visc->Class == dest) return;
		visc->Class = const_cast<UnitTypeClass *>(dest);
		visc->Strength = dest->MaxStrength;
		Apply_Blue_Stats(visc);
	}


	void Grumpy_Fart(UnitClass * visc)
	{
		if (visc == NULL) return;
		Coord coord = visc->Center_Coord();

#if V29_FEATURE_LEVEL >= 4
		ParticleSystemTypeClass const * sys = Find_Particle_System("BlossomGasSys");
		if (sys != NULL) {
			ParticleSystemClass * psys = new ParticleSystemClass(sys, coord);
			if (psys != NULL) {
				psys->Spawn_Held_Particle(coord, coord);
				for (int i = 0; i < 3; i++) {
					Coord puff = coord + Coord(Random_Pick(-200, 200), Random_Pick(-200, 200), 0);
					puff.Z = Map.Get_Height_GL(puff);
					psys->Spawn_Held_Particle(puff, puff);
				}
			}
		}
#endif

		WarheadTypeClass * warhead = WarheadTypeClass::From_Name("Gas");
		if (warhead == NULL) return;

		InfantryClass * victims[BLOSSOM_MAX_VICTIMS];
		int count = 0;
		for (int i = 0; i < Infantry.Count() && count < BLOSSOM_MAX_VICTIMS; i++) {
			InfantryClass * inf = Infantry[i];
			if (!Is_Alive(inf) || !inf->IsDown) continue;
			if (inf->Class->IsTiberiumProof || inf->Has_Ability(ABILITY_TIBERIUM_PROOF)) continue;
			if (Is_Protected(inf)) continue;
			if (visc->House != NULL && inf->House == visc->House) continue;
			if (inf->Distance(coord) <= GRUMPY_FART_RADIUS) {
				victims[count++] = inf;
			}
		}
		for (int i = 0; i < count; i++) {
			if (Is_Alive(victims[i])) {
				int damage = GRUMPY_FART_DAMAGE;
				victims[i]->Take_Damage(damage, 0, warhead, visc);
			}
		}
	}


	/* Lifecycle: baby --(merge of 2, or ~2 min alone)--> adult --(~3-4 min)--> grumpy.
	 * Born-on-blue or standing on blue accrues growth twice as fast. */
	void Visceroid_Age_AI(UnitClass * visc)
	{
		if (visc == NULL || visc->Class == NULL) return;
		GrumpyWatch * watch = Watch_Visceroid(visc);
		if (watch == NULL) return;

		int const stage = Visceroid_Stage(visc);
		if (stage == 0 || stage == 1) {
			int dt = (watch->BlueBorn || Standing_On_Blue(visc)) ? 2 : 1;
			watch->Accrued += Tier() == 4 ? 3 * dt : dt;
		}

		if (stage == 0) {
			if (watch->Accrued >= watch->Need && Rule->LargeVisceroid != NULL) {
				Morph_Visceroid(visc, Rule->LargeVisceroid);
				Arm_Watch(watch, 1);
				DebugString("A baby visceroid grew into an adult.\n");
			}
			return;
		}

		if (stage == 2) {
			if (Frame >= watch->NextFart) {
				Grumpy_Fart(visc);
				watch->NextFart = Frame + Random_Pick(GRUMPY_FART_MIN, GRUMPY_FART_MAX);
			}
			return;
		}

		if (stage == 1 && watch->Accrued >= watch->Need) {
			UnitTypeClass * grumpy = Find_Unit_Type("VISC_GRP");
			if (grumpy != NULL) {
				Morph_Visceroid(visc, grumpy);
				Arm_Watch(watch, 2);
				DebugString("An adult visceroid grew old and grumpy.\n");
			}
		}
	}


	/* Kanesanity+: a blue-meth visceroid feeding on Tiberium splits off a baby and eats the patch. */
	void Blue_Meth_Split(UnitClass * visc)
	{
		if (visc == NULL || visc->Locomotion == NULL || visc->Locomotion->Is_Moving()) return;
		Cell cell = visc->Center_Coord().As_Cell();
		if (!Map.In_Radar(cell)) return;
		CellClass * cellptr = &Map[cell];
		if (cellptr->Tiberium_Type_Here() == TIBERIUM_NONE) return;
		int const chance = Tier() == 4 ? SUPER_SPLIT_CHANCE : By_Tier(SPLIT_CHANCE, SPLIT_CHANCE, INS_SPLIT_CHANCE);
		if (!Percent_Chance(chance)) return;
		if (V29ChaosClass::Visceroid_Count() + PendingViscCount >= Visc_Cap()) return;
		if (Spawn_Visceroid_At(cell, true)) {
			cellptr->Reduce_Tiberium(SPLIT_EAT_LEVELS);
			Map.Radar_Background(cell);
			DebugString("A blue-meth visceroid split in two and ate some Tiberium.\n");
		}
	}


	/*
	 * The engine only poisons infantry when they finish walking into a cell, so a soldier
	 * standing still on Tiberium never died. Tick the poison periodically instead.
	 */
	void Tiberium_Poison_AI(void)
	{
		InfantryClass * victims[256];
		int damages[256];
		int count = 0;
		for (int i = 0; i < Infantry.Count() && count < 256; i++) {
			InfantryClass * inf = Infantry[i];
			if (!Is_Alive(inf) || !inf->IsDown || inf->IsOnBridge) continue;
			if (inf->HeightAGL > 2 * LEVEL_LEPTON_H) continue;
			if (inf->Class->IsTiberiumProof || inf->Has_Ability(ABILITY_TIBERIUM_PROOF)) continue;
			if (Is_Protected(inf)) continue;    // escorts, hostages, heroes in story missions
			if (inf->Locomotion != NULL && inf->Locomotion->Is_Moving()) continue;   // walkers get the engine's per-cell hit
			Cell cell = inf->Get_Coord().As_Cell();
			if (!Map.In_Radar(cell)) continue;
			TiberiumType tib = Map[cell].Tiberium_Type_Here();
			if (tib == TIBERIUM_NONE) continue;
			int damage = Tiberiums[tib]->Power / POISON_POWER_DIVISOR;
			if (damage < POISON_MIN_DAMAGE) damage = POISON_MIN_DAMAGE;
			victims[count] = inf;
			damages[count] = damage;
			count++;
		}
		for (int i = 0; i < count; i++) {
			if (Is_Alive(victims[i])) {
				victims[i]->Take_Damage(damages[i], 0, Rule->C4Warhead, NULL, true);
			}
		}
	}
}


/// <summary>
/// Is V29 spice in effect? Only for skirmish games.
/// </summary>
bool V29ChaosClass::Is_Active(void)
{
	if (Session.Type == GAME_SKIRMISH) return(!Is_Wave_Survival());
	if (Session.Type == GAME_NORMAL) {
		Chaos_Options_Load();
		return(ChaosOptions.Mods && ChaosOptions.Campaign > 0);
	}
	return(false);
}


bool V29ChaosClass::Visceroids_On(void) { return(Is_Active() && Opt().Visceroids); }
bool V29ChaosClass::Kane_On(void)
{
	Chaos_Options_Load();
	/* V32: quotes follow the Kane Quotes switch only, whatever the chaos level. */
	if (Session.Type == GAME_NORMAL) return(ChaosOptions.Mods && ChaosOptions.Kane);
	return(ChaosOptions.Kane);
}


ChaosOptionsType const & Chaos_Options_In_Force(void)
{
	static ChaosOptionsType campaign;
	Chaos_Options_Load();
	if (Session.Type == GAME_NORMAL) {
		bool const on = ChaosOptions.Mods && ChaosOptions.Campaign > 0;
		campaign.Set_All(on);
		campaign.Kane = ChaosOptions.Mods && ChaosOptions.Kane;
		campaign.Plus = on && (ChaosOptions.Campaign >= 2);
		campaign.Insane = on && (ChaosOptions.Campaign >= 3);
		campaign.Balance = ChaosOptions.Mods;
		return(campaign);
	}
	return(ChaosOptions);
}


char const * Chaos_Campaign_Name(int level)
{
	if (level <= 0) return("Off");
	if (level == 1) return("Kanesanity");
	if (level == 2) return("Kanesanity+");
	return("Insane KANE");
}


bool V32_Balance_On(void)
{
	Chaos_Options_Load();
	if (Session.Type == GAME_SKIRMISH) return(ChaosOptions.Balance);
	if (Session.Type == GAME_NORMAL) return(ChaosOptions.Mods);
	return(false);
}


SideType V32_Infantry_Side(TechnoTypeClass const * type, HouseClass const * house)
{
	if (type == NULL || house == NULL) return(SIDE_NONE);
	if (type->What_Am_I() != RTTI_INFANTRYTYPE) return(SIDE_NONE);
	if (!V32_Balance_On()) return(SIDE_NONE);
	SideType side = SIDE_NONE;
	if (house->ActLike >= HOUSE_FIRST && house->ActLike < HouseTypes.Count()) {
		side = HouseTypes[house->ActLike]->Side;
	} else if (house->Class != NULL) {
		side = house->Class->Side;
	}
	return(side);
}


bool V32_Nod_Infantry(TechnoClass const * techno)
{
	if (techno == NULL || techno->RTTI != RTTI_INFANTRY) return(false);
	return(V32_Infantry_Side(static_cast<TechnoTypeClass const *>(techno->Class_Of()), techno->House) == SIDE_NOD);
}


bool V32_Campaign_Modded(void)
{
	Chaos_Options_Load();
	return(Session.Type == GAME_NORMAL && ChaosOptions.Mods);
}


int V32_Bridge_Strength(void)
{
	int strength = Rule->BridgeStrength;
	if (V32_Balance_On()) strength = strength / 2;
	return(strength < 1 ? 1 : strength);
}
bool V29ChaosClass::Plus_On(void) { return(Is_Active() && Opt().Plus); }


ChaosOptionsType ChaosOptions;

namespace {
	char const * const CHAOS_SECTION = "Kanesanity";
	bool ChaosOptionsLoaded = false;
}


void Chaos_Options_Load(bool force)
{
	if (ChaosOptionsLoaded && !force) return;
	ChaosOptionsLoaded = true;
	ChaosOptionsType defaults;
	ChaosOptions.Visceroids = ConfigINI.Get_Bool(CHAOS_SECTION, "Visceroids", defaults.Visceroids);
	ChaosOptions.Poison     = ConfigINI.Get_Bool(CHAOS_SECTION, "Poison", defaults.Poison);
	ChaosOptions.Stampede   = ConfigINI.Get_Bool(CHAOS_SECTION, "Stampede", defaults.Stampede);
	ChaosOptions.Meteors    = ConfigINI.Get_Bool(CHAOS_SECTION, "Meteors", defaults.Meteors);
	ChaosOptions.Creep      = ConfigINI.Get_Bool(CHAOS_SECTION, "Creep", defaults.Creep);
	ChaosOptions.Gas        = ConfigINI.Get_Bool(CHAOS_SECTION, "BlossomGas", defaults.Gas);
	ChaosOptions.Storms     = ConfigINI.Get_Bool(CHAOS_SECTION, "IonStorms", defaults.Storms);
	ChaosOptions.Kane       = ConfigINI.Get_Bool(CHAOS_SECTION, "KaneQuotes", defaults.Kane);
	ChaosOptions.Plus       = ConfigINI.Get_Bool(CHAOS_SECTION, "KanesanityPlus", defaults.Plus);
	ChaosOptions.Insane     = ConfigINI.Get_Bool(CHAOS_SECTION, "InsaneKane", defaults.Insane);
	ChaosOptions.SuperInsane = ConfigINI.Get_Bool(CHAOS_SECTION, "SuperInsaneKane", defaults.SuperInsane);
	ChaosOptions.Balance    = ConfigINI.Get_Bool(CHAOS_SECTION, "BalanceMods", defaults.Balance);
	ChaosOptions.Mods       = ConfigINI.Get_Bool(CHAOS_SECTION, "CampaignMods", defaults.Mods);
	ChaosOptions.Campaign   = ConfigINI.Get_Int(CHAOS_SECTION, "Campaign", defaults.Campaign);
	if (ChaosOptions.Campaign < 0 || ChaosOptions.Campaign > 3) ChaosOptions.Campaign = defaults.Campaign;
}


void Chaos_Options_Store(void)
{
	ChaosOptionsLoaded = true;
	ConfigINI.Put_Bool(CHAOS_SECTION, "Visceroids", ChaosOptions.Visceroids);
	ConfigINI.Put_Bool(CHAOS_SECTION, "Poison", ChaosOptions.Poison);
	ConfigINI.Put_Bool(CHAOS_SECTION, "Stampede", ChaosOptions.Stampede);
	ConfigINI.Put_Bool(CHAOS_SECTION, "Meteors", ChaosOptions.Meteors);
	ConfigINI.Put_Bool(CHAOS_SECTION, "Creep", ChaosOptions.Creep);
	ConfigINI.Put_Bool(CHAOS_SECTION, "BlossomGas", ChaosOptions.Gas);
	ConfigINI.Put_Bool(CHAOS_SECTION, "IonStorms", ChaosOptions.Storms);
	ConfigINI.Put_Bool(CHAOS_SECTION, "KaneQuotes", ChaosOptions.Kane);
	ConfigINI.Put_Bool(CHAOS_SECTION, "KanesanityPlus", ChaosOptions.Plus);
	ConfigINI.Put_Int(CHAOS_SECTION, "Campaign", ChaosOptions.Campaign);
	ConfigINI.Put_Bool(CHAOS_SECTION, "InsaneKane", ChaosOptions.Insane);
	ConfigINI.Put_Bool(CHAOS_SECTION, "SuperInsaneKane", ChaosOptions.SuperInsane);
	ConfigINI.Put_Bool(CHAOS_SECTION, "BalanceMods", ChaosOptions.Balance);
	ConfigINI.Put_Bool(CHAOS_SECTION, "CampaignMods", ChaosOptions.Mods);
}


void V29ChaosClass::Init(void)
{
	Chaos_Options_Load();
	ScriptedStormsChecked = -1;
	if (Is_Active()) {
		DebugString("%s tier %d Kanesanity%s: visceroids=%d poison=%d stampede=%d meteors=%d creep=%d gas=%d storms=%d kane=%d\n",
			Session.Type == GAME_NORMAL ? "Campaign" : "Skirmish", Opt().Tier(), Opt().Plus ? "+" : "", Opt().Visceroids, Opt().Poison, Opt().Stampede,
			Opt().Meteors, Opt().Creep, Opt().Gas, Opt().Storms, Opt().Kane);
	}
	LastFrame = -1;
	for (int i = 0; i < CLEARED_MEMORY; i++) {
		Cleared[i].Where = Cell(-1, -1);
		Cleared[i].When = -1000;
		Cleared[i].Tib = TIBERIUM_NONE;
	}
	PendingViscCount = 0;
	PendingSeedCount = 0;
	GrumpyAgeCount = 0;
	BlueBornCount = 0;
}


int V29ChaosClass::Visceroid_Count(void)
{
	int count = 0;
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * unit = Units[i];
		if (unit != NULL && unit->IsActive && unit->Strength > 0 && Is_Visceroid(unit)) {
			count++;
		}
	}
	return(count);
}


void V29ChaosClass::Queue_Visceroid(Coord const & coord, int tiberium_hint)
{
	if (!Visceroids_On() || ScenarioInit) return;

	Cell cell = coord.As_Cell();
	int tib = tiberium_hint;
	if (tib == TIBERIUM_NONE && Map.In_Radar(cell)) {
		tib = Map[cell].Tiberium_Type_Here();
	}
	if (tib == TIBERIUM_NONE) {
		tib = Recently_Cleared_Type(cell);
	}
	bool const from_blue = Is_Blue_Tiberium(tib);
	int const copies = from_blue ? 2 : 1;
	if (from_blue) {
		DebugString("Blue Tiberium death: queueing two baby visceroids.\n");
	}

	for (int n = 0; n < copies; n++) {
		if (PendingViscCount >= MAX_PENDING) return;
		if (Visceroid_Count() + PendingViscCount >= Visc_Cap()) return;
		PendingVisc[PendingViscCount].Where = cell;
		PendingVisc[PendingViscCount].When = Frame + VISC_SPAWN_DELAY;
		PendingVisc[PendingViscCount].Tib = tib;
		PendingViscCount++;
	}
}


/// <summary>
/// Every infantry or vehicle destroyed while standing on Tiberium leaves a baby visceroid.
/// </summary>
void V29ChaosClass::Note_Tiberium_Cleared(Cell const & cell, int tiberium_type)
{
	if (!Is_Active()) return;
	Cleared[ClearedNext].Where = cell;
	Cleared[ClearedNext].When = Frame;
	Cleared[ClearedNext].Tib = tiberium_type;
	ClearedNext = (ClearedNext + 1) % CLEARED_MEMORY;
}


void V29ChaosClass::Note_Death(FootClass * victim, Coord const & coord, int tiberium_before)
{
	if (!Visceroids_On() || victim == NULL) return;
	if (victim->RTTI != RTTI_INFANTRY && victim->RTTI != RTTI_UNIT) return;
	if (victim->RTTI == RTTI_UNIT && Is_Visceroid((UnitClass *)victim)) return;
	if (victim->IsOnBridge) return;
	if (!Map.In_Radar(coord.As_Cell())) return;

	/* Airborne (jumpjets, falling units) don't count. */
	if (coord.Z > Map.Get_Height_GL(coord) + 2 * LEVEL_LEPTON_H) return;

	/*
	 * Any Tiberium type counts (green Riparius, blue Vinifera, ...). Check what was
	 * under the unit before the hit, what is there now, and whether the cell's
	 * Tiberium was blown away a moment ago - blue Tiberium explodes and clears the
	 * cell before the blast kills the unit standing on it.
	 */
	Cell cell = coord.As_Cell();
	int tib = tiberium_before;
	if (tib == TIBERIUM_NONE && Map.In_Radar(cell)) {
		tib = Map[cell].Tiberium_Type_Here();
	}
	if (tib == TIBERIUM_NONE) {
		tib = Recently_Cleared_Type(cell);
	}
	if (tib == TIBERIUM_NONE && !Was_Recently_Cleared(cell)) return;

	Queue_Visceroid(coord, tib);
}


void V29ChaosClass::Visceroid_Logic(UnitClass * visc)
{
	if (!Visceroids_On() || !Is_Alive(visc)) return;
	Visceroid_Age_AI(visc);
	int const tier = Tier();
	int const period = tier == 4 ? SUPER_VISC_THINK_PERIOD : VISC_THINK_PERIOD;
	if (((Frame + visc->Fetch_ID() * 7) % period) != 0) return;

	if (tier == 4 || (tier >= 2 && (Is_Blue_Born(visc) || (tier >= 3 && Standing_On_Blue(visc))))) {
		Blue_Meth_Split(visc);
		if (!Is_Alive(visc)) return;
	}

	if (visc->Class->IsSmallVisceroid) {
		Visceroid_Seek_Mate(visc);
	}
#if V29_FEATURE_LEVEL >= 1
	else if (visc->Class->IsLargeVisceroid && Opt().Stampede) {
		Visceroid_Stampede(visc);
	}
#endif
}


int V29ChaosClass::Creep_Bonus_Spreads(CellClass const * cellptr, int queue_count)
{
#if V29_FEATURE_LEVEL >= 3
	if (!On(Opt().Creep) || cellptr == NULL) return(0);
	/* Stop the bonus once a large share of the map is already spreading. */
	if (queue_count > Map_Cell_Count() / 6) return(0);

	int neighbours = 0;
	Cell center = cellptr->CellID;
	for (int x = -2; x <= 2; x++) {
		for (int y = -2; y <= 2; y++) {
			if (x == 0 && y == 0) continue;
			Cell cell = center + Cell(x, y);
			if (!Map.In_Radar(cell)) continue;
			if (Map[cell].Tiberium_Type_Here() != TIBERIUM_NONE) neighbours++;
		}
	}
	if (neighbours >= 16) return(2);
	if (neighbours >= 10) return(1);
	return(0);
#else
	(void)cellptr; (void)queue_count;
	return(0);
#endif
}


double V29ChaosClass::Creep_Delay_Scale(void)
{
#if V29_FEATURE_LEVEL >= 3
	if (On(Opt().Creep)) return(By_Tier(CREEP_DELAY_SCALE, PLUS_CREEP_DELAY_SCALE, INS_CREEP_DELAY_SCALE));
#endif
	return(1.0);
}


int V29ChaosClass::Creep_Spread_Cap(int vanilla)
{
#if V29_FEATURE_LEVEL >= 3
	if (On(Opt().Creep)) return(By_Tier(CREEP_SPREAD_CAP, PLUS_CREEP_SPREAD_CAP, INS_CREEP_SPREAD_CAP));
#endif
	return(vanilla);
}


bool V29ChaosClass::Storms_Ground_Aircraft(void)
{
#if V29_FEATURE_LEVEL >= 5
	return(On(Opt().Storms));
#else
	return(false);
#endif
}


void V29ChaosClass::Send_Aircraft_Home(AircraftClass * aircraft)
{
	if (aircraft == NULL) return;
	aircraft->Assign_Target(NULL);
	aircraft->Enter_Idle_Mode();
}


/// <summary>
/// Per frame logic for the V29 events. Called from the main logic loop.
/// </summary>
void V29ChaosClass::AI(void)
{
	if (!Is_Active() || ScenarioInit) return;

	/* A new game, or a loaded save, re-arms all of the timers. A forward jump does not
	 * (window resizes can stall the loop and kept postponing meteors and storms). */
	if (LastFrame < 0 || Frame < LastFrame) {
		Schedule_All();
	}
	LastFrame = Frame;

	if (Opt().Poison && (Frame % POISON_PERIOD) == 0) {
		Tiberium_Poison_AI();
	}

	/* Baby visceroids rising from the dead. */
	for (int i = 0; i < PendingViscCount; ) {
		if (Frame >= PendingVisc[i].When) {
			Spawn_Visceroid_At(PendingVisc[i].Where, Is_Blue_Tiberium(PendingVisc[i].Tib));
			PendingVisc[i] = PendingVisc[--PendingViscCount];
		} else {
			i++;
		}
	}

#if V29_FEATURE_LEVEL >= 2
	for (int i = 0; i < PendingSeedCount; ) {
		if (Frame >= PendingSeed[i].When) {
			Seed_Tiberium(PendingSeed[i].Where);
			PendingSeed[i] = PendingSeed[--PendingSeedCount];
		} else {
			i++;
		}
	}
	if (Frame >= NextMeteor) {
		NextMeteor = Frame + By_Tier(Random_Pick(METEOR_MIN, METEOR_MAX), Random_Pick(PLUS_METEOR_MIN, PLUS_METEOR_MAX), Random_Pick(INS_METEOR_MIN, INS_METEOR_MAX));
		if (Opt().Meteors) Drop_Meteor();
	}
#endif

#if V29_FEATURE_LEVEL >= 4
	if (Opt().Gas && Frame >= NextBlossom) {
		NextBlossom = Frame + BLOSSOM_INTERVAL;
		int bursts = 0;
		int const maxbursts = By_Tier(BLOSSOM_MAX_PER_PASS, PLUS_BLOSSOM_MAX, INS_BLOSSOM_MAX);
		for (int i = 0; i < Terrains.Count() && bursts < maxbursts; i++) {
			TerrainClass * tree = Terrains[i];
			if (tree == NULL || !tree->IsActive || tree->IsInLimbo || tree->Class == NULL) continue;
			if (!tree->Class->IsTiberiumSpawn) continue;
			if (Percent_Chance(By_Tier(BLOSSOM_CHANCE, PLUS_BLOSSOM_CHANCE, INS_BLOSSOM_CHANCE))) {
				Blossom_Burst(tree);
				bursts++;
			}
		}
	}
#endif

#if V29_FEATURE_LEVEL >= 5
	if (Frame >= NextStorm) {
		NextStorm = Frame + By_Tier(Random_Pick(STORM_MIN, STORM_MAX), Random_Pick(PLUS_STORM_MIN, PLUS_STORM_MAX), Random_Pick(INS_STORM_MIN, INS_STORM_MAX));
		if (Opt().Storms && !Mission_Scripts_Storms() && !IonStormClass::Is_Ion_Storm_Active()) {
			IonStormClass::Ion_Storm_Begin(By_Tier(STORM_DURATION, PLUS_STORM_DURATION, INS_STORM_DURATION), STORM_WARNING);
			Speak(VOX_ION_STORM_APPROACHING);
			Session.Messages.Add_Message(NULL, 0, Fetch_String(TXT_ION_STORM_APPROACHING), 0, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), MESSAGE_TICKS_PER_SECOND * 10);
		}
	}

	/* Keep landed aircraft grounded while the storm rages. */
	if (Opt().Storms && IonStormClass::Is_Ion_Storm_Active() && (Frame % 8) == 0) {
		for (int i = 0; i < Feet.Count(); i++) {
			FootClass * foot = Feet[i];
			if (foot == NULL || foot->RTTI != RTTI_AIRCRAFT || foot->IsInLimbo || foot->Locomotion == NULL) continue;
			if (!foot->Locomotion->Is_Ion_Sensitive()) continue;
			if (foot->HeightAGL == 0 && foot->Locomotion->Is_Powered() && !foot->Locomotion->Is_Moving()) {
				foot->Locomotion->Power_Off();
			}
		}
	}
#endif
}


bool V29ChaosClass::Is_Blue_Born(ObjectClass const * obj)
{
	if (!Is_Active() || obj == NULL || obj->RTTI != RTTI_UNIT) return(false);
	UnitClass const * visc = (UnitClass const *)obj;
	if (!Is_Visceroid(visc)) return(false);
	return(Id_Is_Blue_Born(visc->Fetch_ID()));
}


int V29ChaosClass::Strength_Cap(ObjectClass const * obj)
{
	if (obj == NULL || obj->Class_Of() == NULL) return(1);
	int cap = obj->Class_Of()->MaxStrength;
	if (cap < 1) cap = 1;
	if (Is_Blue_Born(obj)) {
		cap *= 2;
	}
	return(cap);
}
