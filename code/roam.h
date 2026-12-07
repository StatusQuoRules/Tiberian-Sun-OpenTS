// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class CCINIClass;

inline constexpr char RoamNodScenario[] = "ROAMNOD.MAP";
inline constexpr char RoamGdiScenario[] = "ROAMGDI.MAP";

bool Is_Roam_Scenario(char const * name);
bool Read_Roam_Map(CCINIClass & scenario, char const * name);
void Populate_Roam_Map();
void Update_Roam_Mode();
