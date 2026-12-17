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

#ifndef __F_GUI_RADIOBUTTON_H__
#define __F_GUI_RADIOBUTTON_H__

#include <gui/control.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{
#if 0
}
#endif

/** A radio button: one of a group, of which one is on.
 * \ingroup gui
 * \par Description:
 *	Drawn by the graphics::ControlLook: a circle filled with the accent
 *	colour and a dot when on.  Turning one on turns off the others in
 *	its group: the radio buttons with the same parent and the same group
 *	name (SetGroup(); "" by default, so all of a view's radio buttons are
 *	one group unless named).  The arrow keys move to the next or previous
 *	button of the group and turn it on.  on_toggled( bool ) is called when
 *	the user turns it on (and when a sibling turns it off).
 *****************************************************************************/
class RadioButton : public Control
{
public:
	typedef std::function<void( bool )> ToggleHandler;

    RadioButton( Rect cFrame, const String& cName, const String& cLabel, Message* pcMessage,
		 uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		 uint32 nFlags  = WID_WILL_DRAW | WID_CLEAR_BACKGROUND | WID_FULL_UPDATE_ON_RESIZE );
    ~RadioButton();

	virtual Point GetPreferredSize( bool bLargest ) const;
	/** Its preferred size: a layout doesn't stretch it */
	virtual Point GetMaxSize() const;
    virtual void	MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	virtual void	MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void	MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
	virtual void	KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers );
	virtual void	Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );

    virtual void PostValueChange( const Variant& cNewValue );
    virtual void LabelChanged( const String& cNewLabel );
    virtual void EnableStatusChanged( bool bIsEnabled );
    virtual bool Invoked( Message* pcMessage );
	virtual void Activated( bool bIsActive );

	/** The group: radio buttons with the same parent and group are
	 *  exclusive.  "" (the default) is a group too. */
	void SetGroup( const String& cGroup );
	const String& GetGroup() const;

	HandlerId on_toggled( ToggleHandler fnHandler );
	bool remove_handler( HandlerId nId );

	/** The state the control look draws it with; for tests. */
	uint32 GetLookState() const;

private:
    RadioButton& operator=( const RadioButton& );
    RadioButton( const RadioButton& );

	void _Select();

    class Private;
    Private *m;
};

}

#endif // __F_GUI_RADIOBUTTON_H__
