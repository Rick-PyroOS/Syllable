/*  libos - the highlevel API library for Pyro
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
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#ifndef __F_GUI_BUSYINDICATOR_H__
#define __F_GUI_BUSYINDICATOR_H__

#include <gui/view.h>

namespace os
{

/** A spinner: something is running and you can't tell how far it is.
 * \ingroup gui
 * \par Description:
 *	Drawn by graphics::ControlLook::DrawBusySpinner(), the same spinner a
 *	busy os::Button shows, in a square as big as the view allows.  It
 *	turns while Start()ed and draws nothing when stopped (so it can hold
 *	its place in a layout).  The look's motion speed sets how fast it
 *	turns; a look without motion leaves it still.
 * \sa Button::SetBusy(), ProgressBar::SetBusy()
 *****************************************************************************/
class BusyIndicator : public View
{
public:
	BusyIndicator( const Rect& cFrame, const String& cName, uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		       uint32 nFlags = WID_WILL_DRAW );
	virtual ~BusyIndicator();

	void Start();
	void Stop();
	bool IsRunning() const;
	/** The spinner's diameter; 0 (the default) is the text's height. */
	void SetIndicatorSize( float vSize );
	float GetIndicatorSize() const;

	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void TimerTick( int nID );
	virtual void AttachedToWindow();
	virtual void DetachedFromWindow();

private:
	BusyIndicator& operator=( const BusyIndicator& );
	BusyIndicator( const BusyIndicator& );
	void _StartTimer();
	void _StopTimer();

	class Private;
	Private* m;
};

}

#endif
