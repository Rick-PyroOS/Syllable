/*  libos - os::StateFader, short fades between a control's states
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 */

#ifndef __F_GUI_STATEFADER_H__
#define __F_GUI_STATEFADER_H__

#include <atheos/types.h>
#include <gui/animate.h>

namespace os
{

class View;

/** Fades a control between its looks as its state changes.
 * \ingroup gui
 * \par Description:
 *	A control that has one calls Update() with its graphics::ControlLook
 *	state flags at the start of each Paint().  For each state it follows
 *	(hover, pressed, focused, checked, disabled) it keeps a level from 0
 *	(off) to 1 (on), and when a flag changes it moves the level there with
 *	os::animate, repainting the control as it goes.  The look asks for the
 *	levels with Level() and blends its colours by them, so only colour and
 *	opacity move, never the layout.
 * \par
 *	What fades and how long, from the look (ControlLook::
 *	GetAnimationDuration()):
 *	- hover: in over ANIM_HOVER_IN, out over the slower ANIM_HOVER_OUT;
 *	- pressed: on at once at mouse-down, so a click never lags, and off
 *	  over ANIM_PRESS when it is let go;
 *	- focus: in over ANIM_FOCUS, out at once, so tabbing through a window
 *	  leaves no trail;
 *	- checked: either way over ANIM_CHECK (check boxes, radio buttons);
 *	- disabled: coming alive over ANIM_ENABLE, going at once.
 * \par
 *	A change before a fade is over goes back from where the level is, in
 *	the part of the time that distance takes, so nothing jumps.  The motion
 *	setting (os::get_motion()) applies: reduced keeps them (they are short
 *	fades), off makes every level jump.
 *****************************************************************************/
class StateFader
{
public:
	/** The fader of pcView: pcView owns it, and its animations stop when
	 *  pcView is deleted or leaves its window */
	explicit StateFader( View* pcView );
	~StateFader();

	/** The control's state now (graphics::ControlLook::State flags): the
	 *  levels head for it.  Call it at the start of Paint() */
	void Update( uint32 nState );
	/** Every level to the state now, at once (a control that was hidden,
	 *  or left its window) */
	void Reset( uint32 nState );
	/** The level of one state flag, 0 to 1 */
	float GetLevel( uint32 nFlag ) const;

	/** How far pcView is into nFlag, 0 to 1: its fader's level, or 1 or 0
	 *  from nState when it has no fader.  What a control look calls */
	static float Level( const View* pcView, uint32 nFlag, uint32 nState );

	class Private;
private:
	StateFader( const StateFader& );
	StateFader& operator=( const StateFader& );
	Private* m;
};

}	// namespace os

#endif	// __F_GUI_STATEFADER_H__
