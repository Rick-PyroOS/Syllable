/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2005 Syllable Team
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

#ifndef	__F_GUI_SLIDER_H__
#define	__F_GUI_SLIDER_H__

#include <limits.h>

#include <atheos/types.h>
#include <gui/control.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{
#if 0
}
#endif // Fool Emacs auto-indent

enum	{ SL_MINSIZE = 8 };

/** A slider: picks a value between a minimum and a maximum.
 * \ingroup gui
 * \par Description:
 *	Drawn by the graphics::ControlLook: a thin rounded track, filled
 *	with the accent colour up to a round knob.  Optional ticks go above
 *	and below (or left and right of) the track, labels for the two ends
 *	under it, and a value string (SetProgStrFormat(), a printf format
 *	for the value) above it.
 * \par
 *	Drag the knob, or click the track to move it there and keep
 *	dragging.  The arrow keys move a small step, Page Up and Page Down a
 *	big step, Home and End go to the ends.  The message carries "value"
 *	and "final" (false while dragging, true at the end); on_changed()
 *	gets the same.
 *****************************************************************************/
class Slider : public Control
{
public:
    enum { TICKS_ABOVE = 0x0001, TICKS_BELOW = 0x0002, TICKS_DISABLED = 0x003,TICKS_LEFT = 0x0001, TICKS_RIGHT = 0x0002 };
    enum knob_mode { KNOB_SQUARE, KNOB_TRIANGLE, KNOB_DIAMOND };

	typedef std::function<void( float vValue, bool bFinal )> ChangeHandler;

    Slider( const Rect& cFrame, const String& cName, Message* pcMsg, uint32 nTickFlags = TICKS_BELOW,
	    int nTickCount = 10, knob_mode eKnobMode = KNOB_SQUARE, orientation eOrientation = HORIZONTAL, uint32 nResizeMask = 0 );
    ~Slider();

    virtual float PosToVal( const Point& cPos ) const;
    virtual Point ValToPos( float vVal ) const;
	/** The knob's rectangle, centred on ( 0, 0 ): add ValToPos(). */
    virtual Rect  GetKnobFrame() const;
	/** The track's rectangle: the line the knob's centre moves along. */
    virtual Rect  GetSliderFrame() const;

	/** Kept for older code; the accent colour fills the track now. */
    virtual void	SetSliderColors( const Color32_s& sColor1, const Color32_s& sColor2 );
    virtual void	GetSliderColors( Color32_s* psColor1, Color32_s* psColor2 ) const;
    virtual void	SetSliderSize( float vSize );
    virtual float	GetSliderSize() const;

    virtual void	SetProgStrFormat( const String& cFormat );
    virtual String GetProgStrFormat() const;
    virtual String GetProgressString() const;

    void		SetStepCount( int nCount );
    int			GetStepCount() const;
    void		SetTickCount( int nCount );
    int			GetTickCount() const;
    void		SetTickFlags( uint32 nFlags );
    uint32		GetTickFlags() const;
    void		SetLimitLabels( const String& cMinLabel, const String& cMaxLabel );
    void		GetLimitLabels( String* pcMinLabel, String* pcMaxLabel );
    virtual void	SetSteps( float vSmall, float vBig );
    virtual void	GetSteps( float* pvSmall, float* pvBig ) const;
    virtual void	SetMinMax( float vMin, float vMax );
	void		GetMinMax( float* pvMin, float* pvMax ) const;

	/** Called as the value changes: bFinal is false while dragging and
	 *  true when the user lets go (or for a key press). */
	HandlerId on_changed( ChangeHandler fnHandler );
	bool remove_handler( HandlerId nId );

    virtual void PostValueChange( const Variant& cNewValue );
    virtual void EnableStatusChanged( bool bIsEnabled );
	virtual bool Invoked( Message* pcMessage );

    virtual void  MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
    virtual void  MouseDown( const Point& cPosition, uint32 nButtons );
    virtual void  MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
    virtual void  KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    virtual void  FrameSized( const Point& cDelta );
    virtual void  Paint( const Rect& cUpdateRect );
    virtual void  Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
    virtual Point GetPreferredSize( bool bLargest ) const;
   	virtual void Activated( bool bIsActive );

	/** The state the control look draws the knob with; for tests. */
	uint32 GetLookState() const;

private:
    Slider& operator=( const Slider& );
    Slider( const Slider& );

	class Private;
	Private *m;
};

}

#endif	// __F_GUI_SLIDER_H__
