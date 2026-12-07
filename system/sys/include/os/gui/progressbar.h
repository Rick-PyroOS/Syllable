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

#ifndef	__F_GUI_PROGRESSBAR_H__
#define	__F_GUI_PROGRESSBAR_H__

#include <gui/view.h>
#include <util/string.h>

namespace os
{
#if 0	// Fool Emacs auto-indent
}
#endif

/** A progress bar.
 * \ingroup gui
 * \par Description:
 *	Drawn by the graphics::ControlLook: a rounded trough with the done
 *	part in the accent colour.  SetProgress() takes 0 to 1.  When how far
 *	along isn't known, SetBusy( true ) slides a band along the trough
 *	until it is turned off.  SetText() puts a line of text above the bar
 *	("Copying 3 of 12 files"); SetShowPercent( true ) puts the percentage
 *	at the right of that line.  The bar is 6 points thick by default
 *	(SetBarThickness()).
 *****************************************************************************/
class ProgressBar : public View
{
public:
    ProgressBar( const Rect& cFrame, const String& cTitle, orientation eOrientation = HORIZONTAL,
	  uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
	  uint32 nFlags = WID_WILL_DRAW | WID_CLEAR_BACKGROUND );
	virtual ~ProgressBar();

    void SetProgress( float vValue );
    float GetProgress() const;

	/** Slide a band along the bar, for work of unknown length. */
	void SetBusy( bool bBusy );
	bool IsBusy() const;
	void SetText( const String& cText );
	const String& GetText() const;
	void SetShowPercent( bool bShow );
	bool GetShowPercent() const;
	void SetBarThickness( float vThickness );
	float GetBarThickness() const;

    virtual Point GetPreferredSize( bool bLargest ) const;
    virtual void AttachedToWindow();
    virtual void DetachedFromWindow();
    virtual void Paint( const Rect& cUpdateRect );
    virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
    virtual void FrameSized( const Point& cDelta );
	virtual void TimerTick( int nID );

	/** Where the busy band is, 0 to 1; for tests. */
	float GetBusyPhase() const;

private:
    ProgressBar& operator=( const ProgressBar& );
    ProgressBar( const ProgressBar& );

	void _StartTimer();
	void _StopTimer();

	class Private;
	Private *m;
};

} // end of namespace

#endif // __F_GUI_PROGRESSBAR_H__
