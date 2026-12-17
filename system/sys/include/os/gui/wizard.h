/*  libos - os::Wizard, os::WizardView and os::WizardPage
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_WIZARD_H__
#define __F_GUI_WIZARD_H__

#include <gui/view.h>
#include <gui/window.h>
#include <gui/stackview.h>
#include <gui/stepindicator.h>
#include <util/callbacklist.h>
#include <functional>

namespace os
{

class WizardView;

/** What an on_next() handler says to do */
enum StepResult
{
	STEP_CONTINUE,	///< Go on to the next page
	STEP_STAY,		///< Stay on this page
	STEP_WAIT		///< Work is under way: Next shows busy until Proceed() or Fail()
};

/** One page of a wizard
 * \ingroup gui
 * \par Description:
 *	Put the page's controls in it (it is a View), and override what it
 *	needs: Entered() to fill it in, Leaving() to check it, NextPage() to
 *	branch.  Next (or Finish) is enabled while it is complete.
 *****************************************************************************/
class WizardPage : public View
{
public:
	/** cTitle and cSubtitle show over the page; the title also names its step */
	WizardPage( const String& cName, const String& cTitle, const String& cSubtitle = "" );
	virtual ~WizardPage();

	String GetTitle() const;
	String GetSubtitle() const;
	void SetTitle( const String& cTitle );
	void SetSubtitle( const String& cSubtitle );

	/** It has become the page shown: nDirection 1 from the one before, -1 back from a later one */
	virtual void Entered( int nDirection );
	/** It is about to go: false keeps it (validation).  The default is true. */
	virtual bool Leaving( int nDirection );
	/** The page Next goes to: -1 (the default) for the next one, or an
	 *  index (branching, skipping) */
	virtual int NextPage();

	/** Enables Next / Finish: true to begin with */
	void SetComplete( bool bComplete );
	bool IsComplete() const;
	WizardView* GetWizard() const;

	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );

private:
	friend class WizardView;
	WizardPage( const WizardPage& );
	WizardPage& operator=( const WizardPage& );
	class Private;
	Private* m;
};

/** A wizard in a view: pages, steps, a header and Back / Next / Cancel
 * \ingroup gui
 * \par Description:
 *	Next checks the page (WizardPage::IsComplete(), Leaving()), runs the
 *	on_next() handlers, and moves on, to WizardPage::NextPage() if it
 *	branches; Back goes back the way it came.  On the last page Next is
 *	Finish (SetFinishLabel()) and runs on_finish().
 *
 *	A handler that starts slow work (copying, asking a server) returns
 *	STEP_WAIT: Next shows a spinner, Back is disabled, and the wizard
 *	waits for Proceed() (it moves on) or Fail() (it stays, the step is
 *	marked in error and the message shows).
 *
 *	Enter is Next and Escape is Cancel.  os::Wizard is the same in a
 *	window of its own.
 * \sa os::Wizard, os::WizardPage, os::StepIndicator, os::StackView
 *****************************************************************************/
class WizardView : public View
{
public:
	/** Where the steps show: a sidebar, along the top, not at all, or
	 *  STEPS_AUTO (the default): a sidebar for 4 steps or more, else the top */
	enum StepStyle { STEPS_AUTO, STEPS_SIDEBAR, STEPS_TOP, STEPS_NONE };

	WizardView( const Rect& cFrame, const String& cName, uint32 nResizeMask = CF_FOLLOW_ALL,
				uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	virtual ~WizardView();

	/** Adds pcPage (owned).  \return its index */
	int AddPage( WizardPage* pcPage );
	int GetPageCount() const;
	WizardPage* GetPage( int nIndex ) const;
	int GetCurrentPage() const;

	void SetStepStyle( StepStyle eStyle );
	StepStyle GetStepStyle() const;
	/** "Finish" by default: "Install", "Create"... */
	void SetFinishLabel( const String& cLabel );
	/** Asked before cancelling, if not empty (the default) */
	void SetCancelConfirm( const String& cQuestion );
	/** Shows a Help button that calls fnHelp */
	void SetHelp( std::function<void( int nPage )> fnHelp );

	// Moving, as the buttons do
	void Next();
	void Back();
	void Cancel();
	/** Goes back to an earlier page on the way it came (a done step) */
	bool GoBackTo( int nPage );
	/** After an on_next() handler returned STEP_WAIT: go on */
	void Proceed();
	/** After STEP_WAIT, or any time: stay, mark the step, show cMessage */
	void Fail( const String& cMessage );
	bool IsWaiting() const;

	// Callbacks
	HandlerId on_page_changed( std::function<void( int nFrom, int nTo )> fnHandler );
	/** Before Next leaves page nPage: what to do */
	HandlerId on_next( std::function<StepResult( int nPage )> fnHandler );
	HandlerId on_finish( std::function<void()> fnHandler );
	/** false keeps the wizard open */
	HandlerId on_cancel( std::function<bool()> fnHandler );
	bool remove_handler( HandlerId nId );

	StepIndicator* GetStepIndicator() const;
	StackView* GetStackView() const;

	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void AttachedToWindow();
	virtual void DetachedFromWindow();
	virtual void FrameSized( const Point& cDelta );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void HandleMessage( Message* pcMessage );

private:
	friend class WizardPage;
	friend class Wizard;
	WizardView( const WizardView& );
	WizardView& operator=( const WizardView& );
	void _Layout();
	void _Update();
	void _GoTo( int nPage, int nDirection );
	void _ReallyCancel();
	void _Advance();

	class Private;
	Private* m;
};

/** A wizard in a window of its own
 * \ingroup gui
 * \par Description:
 *	A os::WizardView filling a window, which closes after Finish or
 *	Cancel.
 * \par Example:
 * \code
 *	Wizard* pcWizard = new Wizard( Rect( 100, 100, 699, 499 ), "new_account", "New account" );
 *	pcWizard->AddPage( new AccountPage() );
 *	pcWizard->AddPage( new KindPage() );
 *	pcWizard->on_next( [=]( int nPage ) {
 *		if( nPage != 1 ) return STEP_CONTINUE;
 *		StartCheck( [=]( bool bOk ) { bOk ? pcWizard->Proceed() : pcWizard->Fail( "The server said no." ); } );
 *		return STEP_WAIT;
 *	} );
 *	pcWizard->on_finish( [=]() { CreateAccount(); } );
 *	pcWizard->Show();
 * \endcode
 *****************************************************************************/
class Wizard : public Window
{
public:
	Wizard( const Rect& cFrame, const String& cName, const String& cTitle, uint32 nFlags = 0 );
	virtual ~Wizard();

	WizardView* GetView() const;

	int AddPage( WizardPage* pcPage );
	void SetStepStyle( WizardView::StepStyle eStyle );
	void SetFinishLabel( const String& cLabel );
	void SetCancelConfirm( const String& cQuestion );
	void Proceed();
	void Fail( const String& cMessage );

	HandlerId on_page_changed( std::function<void( int nFrom, int nTo )> fnHandler );
	HandlerId on_next( std::function<StepResult( int nPage )> fnHandler );
	HandlerId on_finish( std::function<void()> fnHandler );
	HandlerId on_cancel( std::function<bool()> fnHandler );

	/** Closing it is Cancel */
	virtual bool OkToQuit();

private:
	Wizard( const Wizard& );
	Wizard& operator=( const Wizard& );
	class Private;
	Private* m;
};

}

#endif	// __F_GUI_WIZARD_H__
