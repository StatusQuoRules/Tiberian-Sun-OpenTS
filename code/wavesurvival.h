/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

class HouseClass;
class Cell;
class SaveStreamClass;

inline constexpr unsigned int WAVE_SURVIVAL_SAVE_VERSION = 0x57530101u;

enum class WaveFaction { GDI, NOD, MIXED };

struct WaveSurvivalSettings
{
	WaveFaction Faction = WaveFaction::GDI;
	int Preparation = 300;
	int Interval = 180;
	int StartingUnits = 10;
	int AdditionalUnits = 5;
	int Credits = 10000;
	bool EnemyBase = false;

	constexpr std::uint64_t Units_In_Wave(std::uint64_t wave) const
	{
		return StartingUnits + (wave - 1) * AdditionalUnits;
	}
};

void Start_Wave_Survival(WaveSurvivalSettings const & settings);
bool End_Wave_Survival();
bool Is_Wave_Survival();
bool Is_Wave_Enemy(HouseClass const * house);
int Wave_Enemy_House_Count();
void Set_Wave_House(int seat, HouseClass const * house);
Cell Find_Wave_Survival_Start(Cell const & fallback);
void Initialize_Wave_Survival();
void Serialize_Wave_Survival(SaveStreamClass & stream);
void Capture_Wave_Skirmish_Options();
void Resume_Wave_Survival();
void Update_Wave_Survival();
void Wave_Survival_Status(char * buffer, int size);
