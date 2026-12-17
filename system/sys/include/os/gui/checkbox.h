/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 Syllable Team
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
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#ifndef	__F_GUI_CHECKBOX_H__
#define	__F_GUI_CHECKBOX_H__

#include <gui/control.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{
#if 0 // Fool Emacs auto-indent
}
#endif

/** A check box: on or off, and optionally a third, mixed state.
 * \ingroup gui
 * \par Description:
 *	Drawn by the graphics::ControlLook: a rounded box filled with the
 *	accent colour and a tick when on, a dash when partly on.  The value
 *	is true or false, as before.  SetPartial( true ) shows the mixed
 *	state (some of the things it stands for are on); a click on a mixed
 *	box turns it on.  Clicks also call on_toggled( bool ).
 *****************************************************************************/
class CheckBox : public Control
{
public:
	typedef std::function<void( bool )> ToggleHandler;

    CheckBox( Rect cFrame, const String& cName, const String& cLabel, Message* pcMessage,
	      uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags  = WID_WILL_DRAW | WID_CLEAR_BACKGROUND | WID_FULL_UPDATE_ON_RESIZE );
    ~CheckBox();

    virtual Point GetPreferredSize( bool bLargest ) const;
	/** Its preferred size: a layout doesn't stretch it */
	virtual Point GetMaxSize() const;
    virtual void  MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
    virtual void  MouseDown( const Point& cPosition, uint32 nButtons );
    virtual void  MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
    virtual void  KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    virtual void  KeyUp( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    virtual void  Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );

    virtual void PostValueChange( const Variant& cNewValue );
    virtual void LabelChanged( const String& cNewLabel );
    virtual void EnableStatusChanged( bool bIsEnabled );
    virtual bool Invoked( Message* pcMessage );
	virtual void Activated( bool bIsActive );

	/** Show the mixed state (a dash) instead of on or off. */
	void SetPartial( bool bPartial );
	bool IsPartial() const;

	/** Called when the user turns it on or off (not for SetValue() with
	 *  bInvoke false). */
	HandlerId on_toggled( ToggleHandler fnHandler );
	bool remove_handler( HandlerId nId );

	/** The state the control look draws it with; for tests. */
	uint32 GetLookState() const;

private:
    CheckBox& operator=( const CheckBox& );
    CheckBox( const CheckBox& );

	void _Toggle();

	class Private;
	Private *m;
};

}

#endif	//	__F_GUI_CHECKBOX_H__
