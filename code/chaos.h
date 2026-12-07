/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "side.hh"

/*
 * Incremental release level:
 *   0 = V29   baby visceroids from every death on Tiberium (+ babies merge into adults)
 *   1 = V29.1 + visceroid stampede
 *   2 = V29.2 + Tiberium meteors
 *   3 = V29.3 + Tiberium creep (larger fields grow faster)
 *   4 = V29.4 + blossom tree gas bursts
 *   5 = V29.5 + random ion storms that ground aircraft
 */
#ifndef V29_FEATURE_LEVEL
#define V29_FEATURE_LEVEL 5
#endif

/*
 * V30: every chaos feature can be switched on or off from the skirmish setup screen.
 * "Kanesanity" is the normal preset (everything on at normal rates) and "Kanesanity+"
 * is the all-out preset (everything on, faster and more of it, blue-meth visceroids
 * split while feeding on Tiberium). Stored in the settings INI under [Kanesanity].
 */
struct ChaosOptionsType
{
	bool Visceroids = true;     // baby visceroids from deaths on Tiberium, merging, growing up
	bool Poison = true;         // Tiberium poison ticks on infantry standing on Tiberium
	bool Stampede = true;       // adult visceroid herds charge enemy bases
	bool Meteors = true;        // Tiberium meteor strikes
	bool Creep = true;          // faster, size-scaled Tiberium spread
	bool Gas = true;            // blossom tree gas bursts
	bool Storms = true;         // random ion storms that ground aircraft
	bool Kane = true;           // Book of Kane quotes (loading screen and in-game)
	bool Plus = false;          // Kanesanity+ : the all-out preset
	bool Insane = false;        // V32 Insane KANE : beyond Kanesanity+
	bool SuperInsane = false;
	bool Balance = true;        // V32 skirmish balance mods: Nod infantry, double gas, half bridges
	int Campaign = 1;           // story campaign chaos: 0 Off, 1 Kanesanity, 2 Kanesanity+, 3 Insane KANE
	bool Mods = true;           // V32 story campaign master switch (main menu "Campaign Mods")

	/* V32: Kane Quotes is independent of the chaos presets, so it is not part of these. */
	bool All_On(void) const { return(Visceroids && Poison && Stampede && Meteors && Creep && Gas && Storms); }
	void Set_All(bool on) { Visceroids = Poison = Stampede = Meteors = Creep = Gas = Storms = on; }
	int Tier(void) const { return(SuperInsane ? 4 : (Insane ? 3 : (Plus ? 2 : 1))); }
};

/// V32 balance mods in force (skirmish "Balance Mods" box, or campaign Mods On).
bool V32_Balance_On(void);

/// V32: is this infantry owned by a Nod-side house while the balance mods are on?
class TechnoClass;
class HouseClass;
class TechnoTypeClass;
bool V32_Nod_Infantry(TechnoClass const * techno);
SideType V32_Infantry_Side(TechnoTypeClass const * type, HouseClass const * house);

/// V32: is a story mission being played with any non-standard setting (for WON*)?
bool V32_Campaign_Modded(void);

/// V32: bridge strength used for destruction rolls (half with balance mods).
int V32_Bridge_Strength(void);

extern ChaosOptionsType ChaosOptions;

/// Reads [Kanesanity] from the settings INI (once; later calls do nothing unless forced).
void Chaos_Options_Load(bool force = false);

/// Writes [Kanesanity] into the settings INI held in memory. The caller saves the file.
void Chaos_Options_Store(void);

/// The options in force for the game being played: the skirmish switches, or for the
/// story campaign every feature at the chosen campaign level (V31).
ChaosOptionsType const & Chaos_Options_In_Force(void);

/// "Off", "Kanesanity", "Kanesanity+" or "Insane KANE" for a campaign level.
char const * Chaos_Campaign_Name(int level);

class AircraftClass;
class CellClass;
class FootClass;
class ObjectClass;
class UnitClass;

/// <summary>
/// V29 "spice" for skirmish games: Tiberium visceroids from every death on Tiberium,
/// visceroid stampedes, Tiberium meteors, faster and size-scaled Tiberium creep,
/// blossom tree gas bursts and random ion storms that ground aircraft.
/// Everything here is skirmish only; campaign and network games are untouched.
/// None of this state is written to save games. Timers are re-armed relative to the
/// current frame after a load, so old saves remain compatible.
/// </summary>
class V29ChaosClass
{
	public:
		static bool Is_Active(void);

		/// Per feature switches, each already including Is_Active().
		static bool Visceroids_On(void);
		static bool Kane_On(void);
		static bool Plus_On(void);
		static void Init(void);
		static void AI(void);

		/// Called when a foot unit is destroyed, with where it stood just before the hit.
		static void Note_Death(FootClass * victim, Coord const & coord, int tiberium_before);

		/// Remembers a cell whose Tiberium was just wiped out (blue Tiberium chain
		/// reactions clear the cell before their blast kills whoever stood on it).
		static void Note_Tiberium_Cleared(Cell const & cell, int tiberium_type);

		/// Queues a baby visceroid to rise at the given location (subject to the cap).
		static void Queue_Visceroid(Coord const & coord, int tiberium_hint = -1);

		/// Extra per-visceroid behaviour: babies seek each other out, adults stampede.
		static void Visceroid_Logic(UnitClass * visceroid);

		/// Number of extra spreads a Tiberium cell gets for sitting in a large field.
		static int Creep_Bonus_Spreads(CellClass const * cellptr, int queue_count);

		/// Multiplier applied to Tiberium growth/spread delays.
		static double Creep_Delay_Scale(void);

		/// Maximum number of spreads per pass for a Tiberium type.
		static int Creep_Spread_Cap(int vanilla);

		/// Should an ion storm ground airborne aircraft rather than crash them?
		static bool Storms_Ground_Aircraft(void);

		/// Sends an airborne aircraft home because an ion storm is breaking.
		static void Send_Aircraft_Home(AircraftClass * aircraft);

		static int Visceroid_Count(void);

		/// A visceroid that rose from a death on blue Tiberium ('blue meth').
		static bool Is_Blue_Born(ObjectClass const * obj);

		/// Maximum hit points for this object, doubled for blue-born visceroids.
		static int Strength_Cap(ObjectClass const * obj);
};
