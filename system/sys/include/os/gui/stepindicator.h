/*  libos - os::StepIndicator, the steps of a task
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_STEPINDICATOR_H__
#define __F_GUI_STEPINDICATOR_H__

#include <gui/view.h>
#include <util/callbacklist.h>

namespace os
{

/** Numbered steps with titles, and how far along they are
 * \ingroup gui
 * \par Description:
 *	Each step is upcoming, current, done (a check) or in error (a mark
 *	in the error colour).  HORIZONTAL puts the steps across, joined by a
 *	line, with their titles under them; VERTICAL lists them down a
 *	sidebar.  With SetClickable(), clicking a done step calls
 *	on_step_clicked() (a wizard goes back to it).
 * \sa os::Wizard, ControlLook::DrawStep()
 *****************************************************************************/
class StepIndicator : public View
{
public:
	enum StepState { STEP_UPCOMING, STEP_CURRENT, STEP_DONE, STEP_ERROR };

	StepIndicator( const Rect& cFrame, const String& cName, orientation eOrientation = HORIZONTAL,
				   uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
				   uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	virtual ~StepIndicator();

	/** \return the step's index */
	int AddStep( const String& cTitle );
	void SetStepTitle( int nIndex, const String& cTitle );
	String GetStepTitle( int nIndex ) const;
	void RemoveAllSteps();
	int GetStepCount() const;

	void SetStepState( int nIndex, StepState eState );
	StepState GetStepState( int nIndex ) const;
	/** Makes nIndex current, the steps before it done (unless in error)
	 *  and the ones after it upcoming */
	void SetCurrent( int nIndex );
	int GetCurrent() const;

	void SetOrientation( orientation eOrientation );
	orientation GetOrientation() const;
	/** Whether done steps can be clicked */
	void SetClickable( bool bClickable );
	bool IsClickable() const;
	HandlerId on_step_clicked( std::function<void( int nIndex )> fnHandler );
	bool remove_handler( HandlerId nId );

	/** Where step nIndex is drawn (its marker and title) */
	Rect GetStepFrame( int nIndex ) const;

	virtual Point GetPreferredSize( bool bLargest ) const;
	/** As long as there is room for, as thick as it needs */
	virtual Point GetMaxSize() const;
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	virtual void MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void FrameSized( const Point& cDelta );

private:
	StepIndicator( const StepIndicator& );
	StepIndicator& operator=( const StepIndicator& );
	int _StepAt( const Point& cPos ) const;

	class Private;
	Private* m;
};

}

#endif	// __F_GUI_STEPINDICATOR_H__
