/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/GSCREEN.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : GSCREEN.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 12/15/94                                                     *
 *                                                                                             *
 *                  Last Update : January 19, 1995 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   GScreenClass::Add_A_Button -- Add a gadget to the game input system.                      *
 *   GScreenClass::Blit_Display -- Redraw the display from the hidpage to the seenpage.        *
 *   GScreenClass::Flag_To_Redraw -- Flags the display to be redrawn.                          *
 *   GScreenClass::GScreenClass -- Default constructor for GScreenClass.                       *
 *   GScreenClass::Init -- Init's the entire display hierarchy by calling all Init routines.   *
 *   GScreenClass::Init_Clear -- Sets the map to a known state.                                *
 *   GScreenClass::Init_IO -- Initializes the Button list ('Buttons').                         *
 *   GScreenClass::Init_Theater -- Performs theater-specific initializations.                  *
 *   GScreenClass::Input -- Fetches input and processes gadgets.                               *
 *   GScreenClass::One_Time -- Handles one time class setups.                                  *
 *   GScreenClass::Remove_A_Button -- Removes a gadget from the game input system.             *
 *   GScreenClass::Render -- General drawing dispatcher an display update function.            *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "gscreen.h"

#include "_bench.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "_tooltip.h"
#include "_xmouse.h"
#include "bench.h"
#include "cctooltip.h"
#include "gadget.h"
#include "goptions.h"
#include "globals.h"
#include "hostclock.h"
#include "keyboard.h"
#include "mainopt.h"
#include "misc.h"
#include "savestream.h"
#include "session.h"
#include "surface.h"
#include "tactical.h"
#include "video.h"

#include "bench.hh"

#include <algorithm>
#include <cmath>

GadgetClass * GScreenClass::Buttons = NULL;

static double BattlefieldZoom = 1.0;
static Point2D BattlefieldCropOrigin(0, 0);
static Rect BattlefieldBaseMode(0, 0, 0, 0);
static constexpr int MaxBattlefieldWideStep = 4;
static constexpr int NoBattlefieldViewRequest = -1;
static int BattlefieldWideStep = 0;
static int PendingBattlefieldView = NoBattlefieldViewRequest;

#if defined(__APPLE__) && !defined(OPENTS_IOS)
extern "C" BOOL Win32Compat_Adaptive_Window_Enabled(void);
extern "C" BOOL Win32Compat_Window_Point_Size(HWND window, int * width, int * height);

static Rect BattlefieldOriginalMode(0, 0, 0, 0);
static Point2D BattlefieldWindowSize(0, 0);
static unsigned int BattlefieldWindowChanged = 0;
#endif


bool Battlefield_Wide_View_Is_Active(void)
{
	return BattlefieldBaseMode.Is_Valid() || BattlefieldWideStep > 0;
}


static bool Change_Battlefield_View_Size(int width, int height)
{
	Point2D const center = TacticalMap->DesiredTacticalCoord +
		Point2D(TacticalRect.Width / 2, TacticalRect.Height / 2);
	if (!Change_Display_Mode(width, height, false)) {
		return false;
	}
	TacticalMap->Set_Tactical_Position(center -
		Point2D(TacticalRect.Width / 2, TacticalRect.Height / 2));
	return true;
}


void Restore_Battlefield_View(void)
{
	PendingBattlefieldView = NoBattlefieldViewRequest;
#if defined(__APPLE__) && !defined(OPENTS_IOS)
	BattlefieldWindowSize = Point2D(0, 0);
	if (BattlefieldOriginalMode.Is_Valid()) {
		if (TacticalMap && Change_Battlefield_View_Size(BattlefieldOriginalMode.Width, BattlefieldOriginalMode.Height)) {
			BattlefieldOriginalMode = Rect(0, 0, 0, 0);
			BattlefieldWideStep = 0;
		}
		return;
	}
#endif
	if (TacticalMap && Battlefield_Wide_View_Is_Active() &&
		Change_Battlefield_View_Size(BattlefieldBaseMode.Width, BattlefieldBaseMode.Height)) {
		BattlefieldBaseMode = Rect(0, 0, 0, 0);
		BattlefieldWideStep = 0;
	}
}


#if defined(__APPLE__) && !defined(OPENTS_IOS)
static bool Apply_Window_Battlefield_View(int step)
{
	if (!WindowedMode || Options.IntegerScaling || Debug_Map || Session.Play ||
		(Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH)) {
		if (BattlefieldOriginalMode.Is_Valid()) {
			Restore_Battlefield_View();
		}
		return false;
	}

	// Return from the full-screen zoom path before adopting the window's dimensions.
	if (BattlefieldBaseMode.Is_Valid()) {
		Restore_Battlefield_View();
	}
	if (step != NoBattlefieldViewRequest) {
		BattlefieldWideStep = step;
	}

	Point2D size(0, 0);
	if (!Win32Compat_Window_Point_Size(MainWindow, &size.X, &size.Y) || size.X <= 0 || size.Y <= 0) {
		return true;
	}
	unsigned int const now = Host_Milliseconds();
	if (size != BattlefieldWindowSize) {
		BattlefieldWindowSize = size;
		BattlefieldWindowChanged = now;
	}
	if (now - BattlefieldWindowChanged < 180 || GetCapture() == MainWindow) {
		return true;
	}

	Rect const original = BattlefieldOriginalMode.Is_Valid() ? BattlefieldOriginalMode : VisibleRect;
	int const reference_width = Options.WindowWidth > 0 ? Options.WindowWidth : original.Width;
	int const reference_height = Options.WindowHeight > 0 ? Options.WindowHeight : original.Height;
	double const normal_scale = std::max(double(original.Width) / reference_width,
		double(original.Height) / reference_height);
	double const min_scale = std::max(640.0 / size.X, 400.0 / size.Y);
	double const max_scale = std::min(3840.0 / size.X, 2160.0 / size.Y);
	double const base_scale = std::min(max_scale, std::max(min_scale, normal_scale));
	int const last_step = std::clamp(static_cast<int>(std::ceil((max_scale / base_scale - 1.0) * 4.0)),
		0, MaxBattlefieldWideStep);
	BattlefieldWideStep = std::min(BattlefieldWideStep, last_step);
	double const scale = std::min(max_scale, base_scale * (1.0 + BattlefieldWideStep * 0.25));
	int const width = std::max(640, static_cast<int>(std::lround(size.X * scale)) & ~1);
	int const height = std::max(400, static_cast<int>(std::lround(size.Y * scale)) & ~1);
	if ((width != VisibleRect.Width || height != VisibleRect.Height) && Change_Battlefield_View_Size(width, height)) {
		BattlefieldOriginalMode = original;
	}
	return true;
}
#endif


void Apply_Pending_Battlefield_View(void)
{
	int step = PendingBattlefieldView;
	PendingBattlefieldView = NoBattlefieldViewRequest;
	if (!GameInFocus || !ScenarioActive || !TacticalActive || SpecialDialog != SDLG_NONE || IgnoreInput || !TacticalMap) {
		return;
	}
#if defined(__APPLE__) && !defined(OPENTS_IOS)
	if (Win32Compat_Adaptive_Window_Enabled() && Apply_Window_Battlefield_View(step)) {
		return;
	}
#endif
	if (step == NoBattlefieldViewRequest) {
		return;
	}

	if (step == 0) {
		Restore_Battlefield_View();
		return;
	}

	Rect const base = Battlefield_Wide_View_Is_Active() ? BattlefieldBaseMode : VisibleRect;
	double const limit = std::max(1.0, std::min(3840.0 / base.Width, 2160.0 / base.Height));
	step = std::min(step, static_cast<int>(std::ceil((limit - 1.0) * 4.0)));
	double const scale = std::min(1.0 + step * 0.25, limit);
	int const width = static_cast<int>(std::lround(base.Width * scale));
	int const height = static_cast<int>(std::lround(base.Height * scale));
	if (width == VisibleRect.Width && height == VisibleRect.Height) {
		return;
	}

	if (Change_Battlefield_View_Size(width, height)) {
		BattlefieldBaseMode = base;
		BattlefieldWideStep = step;
	}
}


static bool Can_Present_Battlefield_Zoom(void)
{
	return ScenarioActive && TacticalActive && !Debug_Map && TacticalMap &&
		TacticalMap->ZoomFactor == 1.0 && TacticalRect.Is_Valid() && CompositeSurface &&
		TacticalRect.Width == CompositeSurface->Get_Width() &&
		TacticalRect.Y + TacticalRect.Height == CompositeSurface->Get_Height();
}


bool Battlefield_Zoom_Is_Active(void)
{
	return BattlefieldZoom > 1.0 && Can_Present_Battlefield_Zoom();
}


Rect Battlefield_Zoom_Crop(void)
{
	int const width = std::max(1, static_cast<int>(TacticalRect.Width / BattlefieldZoom));
	int const height = std::max(1, static_cast<int>(TacticalRect.Height / BattlefieldZoom));
	return Rect(std::clamp(BattlefieldCropOrigin.X, 0, TacticalRect.Width - width),
		std::clamp(BattlefieldCropOrigin.Y, 0, TacticalRect.Height - height), width, height);
}


Point2D Battlefield_View_To_Map(Point2D const & point)
{
	if (!Battlefield_Zoom_Is_Active()) {
		return point;
	}

	Rect const crop = Battlefield_Zoom_Crop();
	int const x = std::clamp(point.X, 0, TacticalRect.Width - 1);
	int const y = std::clamp(point.Y, 0, TacticalRect.Height - 1);
	return Point2D(crop.X + x * crop.Width / TacticalRect.Width,
		crop.Y + y * crop.Height / TacticalRect.Height);
}


void Reset_Battlefield_Zoom(void)
{
	BattlefieldZoom = 1.0;
	BattlefieldCropOrigin = Point2D(0, 0);
}


bool Change_Battlefield_Zoom(Point2D const & cursor, double wheel_steps, bool reset)
{
	if (!Can_Present_Battlefield_Zoom() || !GameActive || IgnoreInput ||
		SpecialDialog != SDLG_NONE || !GameInFocus || !TacticalRect.Is_Point_Within(cursor)) {
		return false;
	}

	if (GetCapture() != MainWindow) {
		int const wide_step = PendingBattlefieldView == NoBattlefieldViewRequest ?
			BattlefieldWideStep : PendingBattlefieldView;
		if (wide_step > 0 || Battlefield_Wide_View_Is_Active()) {
			PendingBattlefieldView = reset ? 0 :
				std::clamp(wide_step + (wheel_steps < 0.0 ? 1 : -1), 0, MaxBattlefieldWideStep);
			return true;
		}
		if (!reset && BattlefieldZoom == 1.0 && wheel_steps < 0.0 && !Session.Play &&
			(Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH)) {
			PendingBattlefieldView = 1;
			return true;
		}
		Point2D const anchor = cursor - TacticalRect.Top_Left();
		Point2D const map_point = Battlefield_View_To_Map(anchor);
		if (reset) {
			Reset_Battlefield_Zoom();
		} else {
			BattlefieldZoom = std::clamp(BattlefieldZoom * std::pow(1.1, wheel_steps), 1.0, 2.0);
			Rect const crop = Battlefield_Zoom_Crop();
			BattlefieldCropOrigin = Point2D(
				std::clamp(map_point.X - anchor.X * crop.Width / TacticalRect.Width, 0, TacticalRect.Width - crop.Width),
				std::clamp(map_point.Y - anchor.Y * crop.Height / TacticalRect.Height, 0, TacticalRect.Height - crop.Height));
		}
		TacticalMap->Set_Tactical_Position(TacticalMap->DesiredTacticalCoord);
		Map.Flag_To_Redraw();
	}
	return true;
}



/***********************************************************************************************
 * GScreenClass::GScreenClass -- Default constructor for GScreenClass.                         *
 *                                                                                             *
 *    This constructor merely sets the display system, so that it will redraw the first time   *
 *    the render function is called.                                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
GScreenClass::GScreenClass(void) :
	ScreenX(0),
	ScreenY(0),
	DrawFlags(GS_REDRAW_ALL)
{
}


/// <summary>
/// Lists the members the game screen holds.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void GScreenClass::Serialize(SaveStreamClass & stream)
{
	// Buttons -- the input button list, rebuilt from scratch by Init_IO.
	stream.Serialize(ScreenX);
	stream.Serialize(ScreenY);
	// DrawFlags -- a redraw request covers a single frame, and the load asks for a full one.
}


/***********************************************************************************************
 * GScreenClass::One_Time -- Handles one time class setups.                                    *
 *                                                                                             *
 * This routine (and all those that overload it) must perform truly one-time initialization.   *
 * Such init's would normally be done in the constructor, but other aspects of the game may    *
 * not have been initialized at the time the constructors are called (such as the file system, *
 * the display, or other WWLIB subsystems), so many initializations should be deferred to the  *
 * One_Time init's.                                                                            *
 *                                                                                             *
 * Any variables set in this routine should be declared as static, so they won't be modified   *
 * by the load/save process.  Non-static variables will be over-written by a loaded game.      *
 *                                                                                             *
 * This function allocates the shadow buffer that is used for quick screen updates. If         *
 * there were any data files to load, they would be loaded at this time as well.               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this routine only ONCE at the beginning of the game.                       *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::One_Time(void)
{
	Buttons = 0;
}


/***********************************************************************************************
 * GScreenClass::Init -- Init's the entire display hierarchy by calling all Init routines.     *
 *                                                                                             *
 * This routine shouldn't be overloaded.  It's the main map initialization routine, and will   *
 * perform a complete map initialization, from mixfiles to clearing the buffers.  Calling this *
 * routine results in calling every initialization routine in the entire map hierarchy.        *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      theater      theater to initialize to                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/28/1994 BR : Created.                                                                  *
 *=============================================================================================*/
void GScreenClass::Init(TheaterType theater)
{
	Init_Clear();
	Init_IO();
}


/***********************************************************************************************
 * GScreenClass::Init_Clear -- Sets the map to a known state.                                  *
 *                                                                                             *
 * This routine (and those that overload it) clears any buffers and variables to a known       *
 * state.  It assumes that all buffers are allocated & valid.  The map should be displayable   *
 * after calling this function, and should draw basically an empty display.                    *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      none.                                                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/28/1994 BR : Created.                                                                  *
 *=============================================================================================*/
void GScreenClass::Init_Clear(void)
{
	Reset_Battlefield_Zoom();
	DrawFlags = GS_REDRAW_ALL;
}


/***********************************************************************************************
 * GScreenClass::Init_IO -- Initializes the Button list ('Buttons').                           *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      none.                                                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/28/1994 BR : Created.                                                                  *
 *=============================================================================================*/
void GScreenClass::Init_IO(void)
{
	/*
	**	Reset the button list.  This means that any other elements of the map that need
	**	buttons must attach them after this routine is called!
	*/
	Buttons = 0;
}


/***********************************************************************************************
 * GScreenClass::Flag_To_Redraw -- Flags the display to be redrawn.                            *
 *                                                                                             *
 *    This function is used to flag the display system whether any rendering is needed. The    *
 *    parameter tells the system either to redraw EVERYTHING, or just that something somewhere *
 *    has changed and the individual Draw_It functions must be called. When a sub system       *
 *    determines that it needs to render something local to itself, it would call this routine *
 *    with a false parameter. If the entire screen gets trashed or needs to be rebuilt, then   *
 *    this routine will be called with a true parameter.                                       *
 *                                                                                             *
 * INPUT:   complete -- bool; Should the ENTIRE screen be redrawn?                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This doesn't actually draw the screen, it merely sets flags so that when the    *
 *             Render() function is called, the appropriate drawing steps will be performed.   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Flag_To_Redraw(GScreenRedrawFlags flags)
{
	if (TacticalMap != NULL) {
		TacticalMap->IsToRedraw = true;
	}

	if (flags != GS_REDRAW_DIRTY) {
		if (DrawFlags != GS_REDRAW_ALL) {
			DrawFlags = flags;
		}
		Map.Increment_Redraw_Counter();
	}
}


/***********************************************************************************************
 * GScreenClass::Input -- Fetches input and processes gadgets.                                 *
 *                                                                                             *
 *    This routine will fetch the keyboard/mouse input and dispatch this through the gadget    *
 *    system.                                                                                  *
 *                                                                                             *
 * INPUT:   key      -- Reference to the key code (for future examination).                    *
 *                                                                                             *
 *          x,y      -- Reference to mouse coordinates (for future examination).               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Input(KeyNumType & key, int & x, int & y)
{
	x = Get_Mouse_X();
	y = Get_Mouse_Y();

	if (Buttons != NULL) {

		/*
		**	If any buttons need redrawing, they will do so in the Input routine, and
		**	they should draw themselves to the HidPage.  So, flag ourselves for a Blit
		**	to show the newly drawn buttons.
		*/
		if (Buttons->Is_List_To_Redraw()) {
			Flag_To_Redraw();
		}

		Surface * oldpage = LogicalSurface;
		LogicalSurface = HiddenSurface;

		key = Buttons->Input();

		LogicalSurface = oldpage;

	} else {
		key = Keyboard->Check();

		if (key != 0) {
			key = Keyboard->Get();
		}
	}

	AI(key, Point2D(x, y));
}


/***********************************************************************************************
 * GScreenClass::Add_A_Button -- Add a gadget to the game input system.                        *
 *                                                                                             *
 *    This will add a gadget to the game input system. The gadget will be processed in         *
 *    subsequent calls to the GScreenClass::Input() function.                                  *
 *                                                                                             *
 * INPUT:   gadget   -- Reference to the gadget that will be added to the input system.        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Add_A_Button(GadgetClass & gadget)
{
	/*
	**	If this gadget is already in the list, remove it before adding it in:
	**	- If 1st gadget in list, use Remove_A_Button to remove it, to reset the
	**	value of 'Buttons' appropriately
	**	- Otherwise, just call the Remove function for that gadget to remove it
	**	from any list it may be in
	*/
	if (Buttons == &gadget) {
		Remove_A_Button(gadget);
	} else {
		gadget.Remove();
	}

	/*
	**	Now add the gadget to our list:
	**	- If there are not buttons, start the list with this one
	**	- Otherwise, add it to the tail of the existing list
	*/
	if (Buttons) {
		gadget.Add_Tail(*Buttons);
	} else {
		Buttons = &gadget;
	}
}


/***********************************************************************************************
 * GScreenClass::Remove_A_Button -- Removes a gadget from the game input system.               *
 *                                                                                             *
 * INPUT:   gadget   -- Reference to the gadget that will be removed from the input system.    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   'gadget' MUST be already a part of 'Buttons', or the new value of 'Buttons'     *
 *               will be invalid!                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Remove_A_Button(GadgetClass & gadget)
{
	Buttons = (GadgetClass *)gadget.Remove();
}


/***********************************************************************************************
 * GScreenClass::Render -- General drawing dispatcher an display update function.              *
 *                                                                                             *
 *    This routine should be called in the main game loop (once every game frame). It will     *
 *    call the Draw_It() function if necessary. All rendering is performed to the LogicPage    *
 *    which is set to the HIDPAGE. After rendering has been performed, the HIDPAGE is          *
 *    copied to the visible page.                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This actually updates the graphic display. As a result it can take quite a      *
 *             while to perform.                                                               *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Render(void)
{
	BStart(BENCH_GSCREEN_RENDER);

	Surface * oldpage = LogicalSurface;
	LogicalSurface = CompositeSurface;

	bool redraw = DrawFlags != GS_REDRAW_DIRTY;
	bool complete = DrawFlags == GS_REDRAW_ALL;

	TacticalMap->Render(*CompositeSurface, redraw, DRAW_PASS_PAN);
	TacticalMap->Render(*CompositeSurface, redraw, DRAW_PASS_BACKGROUND);
	Draw_It(complete);
	TacticalMap->Render(*CompositeSurface, redraw, DRAW_PASS_FOREGROUND);

	if (Buttons) Buttons->Draw_All(false);

#ifdef _DEBUG
	/*
	**	Draw the Editor's buttons
	*/
	if (Debug_Map) {
		if (Buttons) {
			Buttons->Draw_All();
		}
	}
#endif
	/*
	**	Draw the multiplayer message system to the Hidpage at this point.
	**	This way, they'll Blit along with the rest of the map.
	*/
	Session.Messages.Draw();

	if (ToolTips != NULL) {
		ToolTips->Draw_Current();
	}

	Blit_Display();
	DrawFlags = GS_REDRAW_DIRTY;

	BEnd(BENCH_GSCREEN_RENDER);
	LogicalSurface = oldpage;
}


/***********************************************************************************************
 * GScreenClass::Blit_Display -- Redraw the display from the hidpage to the seenpage.          *
 *                                                                                             *
 *    This routine is used to copy the correct display from the HIDPAGE                        *
 *    to the SEENPAGE.                                                                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   02/14/1994 JLB : Created.                                                                 *
 *   05/01/1994 JLB : Converted to member function.                                            *
 *=============================================================================================*/
void GScreenClass::Blit_Display(void)
{
	BStart(BENCH_BLIT_DISPLAY);
	Update_Visible_Surface(CompositeSurface, NULL);
	BEnd(BENCH_BLIT_DISPLAY);
}


/// <summary>
/// Presents a rendered surface onto the visible surface.
/// This is the low level routine that gets a finished frame in front of the player. The
/// destination is the visible surface, adjusted for the screen shake and for a sidebar
/// sitting on the left, and the source is narrowed when the tactical map is zoomed. Any
/// strip that the shake has left uncovered is filled with black.
/// </summary>
/// <param name="surface">The surface holding the frame to present.</param>
/// <param name="rect">The portion of the surface to present, or NULL for all of it.</param>
void Update_Visible_Surface(Surface *surface, Rect *rect)
{
	if (rect == NULL && surface == CompositeSurface && Battlefield_Zoom_Is_Active()) {
		Rect const crop = Battlefield_Zoom_Crop() + Point2D(0, TacticalRect.Y);
		Rect const top_bar(0, 0, TacticalRect.Width, TacticalRect.Y);
		VisibleSurface->Blit_From(top_bar + Point2D(TacticalRect.X, 0), *surface, top_bar);
		Rect const shaken_map(Map.ScreenX, Map.ScreenY, TacticalRect.Width, TacticalRect.Height);
		if (Map.ScreenX || Map.ScreenY) {
			VisibleSurface->Fill_Rect(TacticalRect, 0);
		}
		if (VisibleSurface->Blit_From(TacticalRect, shaken_map, *surface, surface->Get_Rect(), crop)) {
			if (ToolTips != NULL) {
				ToolTips->Draw_Zoomed_Tactical();
			}
			Video_Present_If_Dirty();
			return;
		}
	}

	Rect fill_rect;

	if (rect == NULL) {
		fill_rect = surface->Get_Rect();
		rect = &fill_rect;
	}

	Rect dest_rect(0, 0, surface->Get_Width(), surface->Get_Height());

	/// Screen shake handling
	if (Map.ScreenX == 0 && Map.ScreenY == 0) {
		// Do nothing
	} else {
		if (Map.ScreenX > 0) {
			dest_rect.X += Map.ScreenX;
			dest_rect.Width -= Map.ScreenX;
		} else if (Map.ScreenX < 0) {
			dest_rect.Width += Map.ScreenX;
		}
		if (Map.ScreenY > 0) {
			dest_rect.Y += Map.ScreenY;
			dest_rect.Height -= Map.ScreenY;
		} else if (Map.ScreenY < 0) {
			dest_rect.Height += Map.ScreenY;
		}
	}

	/// Adjust for sidebar position
	if (!Options.IsSidebarOnRight && !Debug_Map) {
		dest_rect.X += std::max(std::min(SidebarSurface->Get_Width(), VisibleRect.Width - dest_rect.Width), 0);
	}

	/*
	 * Copy input rect to source rect
	 */
	Rect src_rect = *rect;

	/// Apply zoom factor if tactical map is zoomed
	if (TacticalMap && (TacticalMap->ZoomFactor != 1.0)) {

		/*
		 * Compute zoomed source rect centered
		 */
		int zoom_surface_width = surface->Get_Width();
		int zoom_surface_height = surface->Get_Height();

		Rect tmp;
		double zoomed_width = (double)zoom_surface_width / TacticalMap->ZoomFactor;
		tmp.X = (int)(((double)zoom_surface_width - zoomed_width) / 2.0);
		double zoomed_height = (double)zoom_surface_height / TacticalMap->ZoomFactor;
		tmp.Y = (int)(((double)zoom_surface_height - zoomed_height) / 2.0);
		tmp.Width = (int)zoomed_width;
		tmp.Height = (int)zoomed_height;

		src_rect = tmp;

	} else {

		if (src_rect.Width >= dest_rect.Width) {
			src_rect.Width = dest_rect.Width;
		}
		if (src_rect.Height >= dest_rect.Height) {
			src_rect.Height = dest_rect.Height;
		}

	}

	if (Map.ScreenY < 0) {
		src_rect.Y -= Map.ScreenY;
	}

	if (Map.ScreenX < 0) {
		src_rect.X -= Map.ScreenX;
	}

	/// Draw filler for X offset
	if (Map.ScreenX != 0) {
		fill_rect.Set(fill_rect.X, 0, abs(Map.ScreenX), surface->Get_Height());
		fill_rect.X = Map.ScreenX < 0 ? dest_rect.X + dest_rect.Width : dest_rect.X - Map.ScreenX;

		VisibleSurface->Fill_Rect(VisibleSurface->Get_Rect(), fill_rect, 0);
	}

	/// Draw filler for Y offset
	if (Map.ScreenY != 0) {
		fill_rect.Set(0, fill_rect.Y, surface->Get_Width(), abs(Map.ScreenY));
		fill_rect.Y = Map.ScreenY < 0 ? dest_rect.Y + dest_rect.Height : dest_rect.Y - Map.ScreenY;

		VisibleSurface->Fill_Rect(VisibleSurface->Get_Rect(), fill_rect, 0);
	}

	/*
	 * Now blit the source surface to the visible surface
	 */
	VisibleSurface->Blit_From(dest_rect, *surface, src_rect, false, true);

	Video_Present_If_Dirty();
}


/// <summary>
/// Performs the per frame logic for the game screen.
/// This routine eases the screen shake offset back toward its resting position, so that a
/// jolt requested by an explosion or a superweapon settles down of its own accord. Derived
/// screens call this routine from their own logic pass.
/// </summary>
/// <param name="xy">The current mouse position.</param>
void GScreenClass::AI(KeyNumType &, Point2D const & xy)
{
	ScreenX < 0 ? ScreenX += 1 : ScreenX > 0 ? ScreenX -= 1 : 0;
	ScreenY < 0 ? ScreenY += 1 : ScreenY > 0 ? ScreenY -= 1 : 0;
}
