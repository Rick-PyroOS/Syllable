/*  libos - os::Switch, an on/off switch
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

#ifndef __F_GUI_SWITCH_H__
#define __F_GUI_SWITCH_H__

#include <gui/control.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{

/** \brief An on/off switch: a track with a thumb that slides.
 * \ingroup gui
 * \par Description:
 *	For a setting that takes effect at once (Wi-Fi on, dark mode), where a
 *	CheckBox is for a choice confirmed later.  The value is a bool
 *	(SetValue( true ), GetValue().AsBool()).  A click, Space or Return
 *	flips it; dragging the thumb past the middle and letting go does too.
 *	The thumb slides to its end with os::animate (ANIM_TOGGLE, from the
 *	control look), on the window's looper; with motion off it jumps.
 * \par
 *	Drawn by graphics::ControlLook::DrawSwitch(), regular or small
 *	(SetSize()), with the label on its right or left (SetLabelPosition()).
 *	Changes by the user call on_toggled( bool ) and send the control's
 *	message; on_click() is called for each click or key press that flips
 *	it.
 *****************************************************************************/
class Switch : public Control
{
public:
	enum SwitchSize { SIZE_REGULAR, SIZE_SMALL };
	enum LabelPosition { LABEL_RIGHT, LABEL_LEFT };

	typedef std::function<void( bool )> ToggleHandler;
	typedef std::function<void()> ClickHandler;

	Switch( const Rect& cFrame, const String& cName, const String& cLabel, Message* pcMessage = NULL,
		uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~Switch();

	void SetSize( SwitchSize eSize );
	SwitchSize GetSize() const;
	void SetLabelPosition( LabelPosition ePosition );
	LabelPosition GetLabelPosition() const;

	/** Called when the user turns it on or off (not for SetValue()) */
	HandlerId on_toggled( ToggleHandler fnHandler );
	/** Called for a click, Space or Return that flips it */
	HandlerId on_click( ClickHandler fnHandler );
	bool remove_handler( HandlerId nId );

	/** Where the thumb is now: 0 off to 1 on, between while it slides or
	 *  is dragged; for tests */
	float GetThumbPosition() const;
	/** Where the track is in the view */
	Rect GetTrackRect() const;
	/** The state the control look draws it with; for tests */
	uint32 GetLookState() const;
	virtual Point GetPreferredSize( bool bLargest ) const;
	/** Its preferred size: a layout doesn't stretch it */
	virtual Point GetMaxSize() const;
	virtual void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	virtual void MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void KeyUp( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void PostValueChange( const Variant& cNewValue );
	virtual void LabelChanged( const String& cNewLabel );
	virtual void EnableStatusChanged( bool bIsEnabled );
	virtual bool Invoked( Message* pcMessage );
	virtual void Activated( bool bIsActive );
	virtual void DetachedFromWindow();

private:
	Switch( const Switch& );
	Switch& operator=( const Switch& );

	void _Flip();
	void _Animate();
	float _PositionAt( float x ) const;

	class Private;
	Private* m;
};

}	// namespace os

#endif	// __F_GUI_SWITCH_H__
