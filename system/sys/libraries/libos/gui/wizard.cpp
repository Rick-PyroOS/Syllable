/*  libos - os::Wizard, os::WizardView and os::WizardPage
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <algorithm>
#include <vector>
#include <gui/wizard.h>
#include <gui/button.h>
#include <gui/stringview.h>
#include <gui/requesters.h>
#include <gui/animate.h>
#include <gui/layoutbuilder.h>
#include <util/invoker.h>
#include <util/message.h>
#include <util/shortcutkey.h>
#include <graphics/controllook.h>

using namespace os;

static const HandlerId FIRST_WIZARD_HANDLER = 0x53000000;
static const float MARGIN = 16.0f;
static const float BUTTON_GAP = 8.0f;
static const float SIDEBAR_MIN = 170.0f;

enum { M_CONFIRM_CANCEL = 0x7e570300 };

// ------------------------------------------------------------------
// WizardPage

class WizardPage::Private
{
public:
	String m_cTitle;
	String m_cSubtitle;
	bool m_bComplete;
	WizardView* m_pcWizard;
};

WizardPage::WizardPage( const String& cName, const String& cTitle, const String& cSubtitle )
	: View( Rect( 0, 0, 1, 1 ), cName, CF_FOLLOW_ALL, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE )
{
	m = new Private;
	m->m_cTitle = cTitle;
	m->m_cSubtitle = cSubtitle;
	m->m_bComplete = true;
	m->m_pcWizard = NULL;
}

WizardPage::~WizardPage()
{
	delete m;
}

String WizardPage::GetTitle() const { return m->m_cTitle; }
String WizardPage::GetSubtitle() const { return m->m_cSubtitle; }

void WizardPage::SetTitle( const String& cTitle )
{
	m->m_cTitle = cTitle;
	if( m->m_pcWizard != NULL )
		m->m_pcWizard->_Update();
}

void WizardPage::SetSubtitle( const String& cSubtitle )
{
	m->m_cSubtitle = cSubtitle;
	if( m->m_pcWizard != NULL )
		m->m_pcWizard->_Update();
}

void WizardPage::Entered( int nDirection ) {}
bool WizardPage::Leaving( int nDirection ) { return true; }
int WizardPage::NextPage() { return -1; }

void WizardPage::SetComplete( bool bComplete )
{
	if( bComplete == m->m_bComplete )
		return;
	m->m_bComplete = bComplete;
	if( m->m_pcWizard != NULL )
		m->m_pcWizard->_Update();
}

bool WizardPage::IsComplete() const
{
	return m->m_bComplete;
}

WizardView* WizardPage::GetWizard() const
{
	return m->m_pcWizard;
}

void WizardPage::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook::Get()->DrawBackground( cGraphics, this, cUpdateRect, 0 );
}

// ------------------------------------------------------------------
// WizardView

class WizardView::Private
{
public:
	Private()
	{
		m_eStepStyle = STEPS_AUTO;
		m_cFinishLabel = "Finish";
		m_nCurrent = -1;
		m_bWaiting = false;
		m_bFailed = false;
		m_nNextId = FIRST_WIZARD_HANDLER;
		m_pcHelp = NULL;
		m_bStepsHidden = false;
		m_bSubtitleHidden = false;
		m_bMessageHidden = false;
		m_pcSidebarLayout = m_pcTopStepsLayout = m_pcButtonsLayout = NULL;
		m_nLayoutKey = -1;
	}
	bool m_bStepsHidden;
	std::vector<WizardPage*> m_cPages;
	std::vector<int> m_cHistory;	// The pages Next came through, for Back
	StepStyle m_eStepStyle;
	String m_cFinishLabel;
	String m_cCancelConfirm;
	String m_cError;
	int m_nCurrent;
	bool m_bWaiting;
	bool m_bFailed;
	HandlerId m_nNextId;

	StepIndicator* m_pcSteps;
	StackView* m_pcStack;
	StringView* m_pcTitle;
	StringView* m_pcSubtitle;
	StringView* m_pcMessage;
	Button* m_pcBack;
	Button* m_pcNext;
	Button* m_pcCancel;
	Button* m_pcHelp;
	std::function<void( int )> m_fnHelp;
	// The layout's parts the painting follows (NULL when not there), and
	// what it was built for
	GroupLayout* m_pcSidebarLayout;
	GroupLayout* m_pcTopStepsLayout;
	GroupLayout* m_pcButtonsLayout;
	int m_nLayoutKey;
	bool m_bSubtitleHidden;
	bool m_bMessageHidden;

	// Shows or hides a part, keeping count of our own hides
	static void Shown( View* pcView, bool& bHidden, bool bShow )
	{
		if( bShow == !bHidden )
			return;
		pcView->Show( bShow );
		bHidden = !bShow;
	}

	CallbackList<int, int> m_cChanged;
	CallbackList<> m_cFinished;
	std::vector<std::pair<HandlerId, std::function<StepResult( int )> > > m_cNext;
	std::vector<std::pair<HandlerId, std::function<bool()> > > m_cCancel;
	std::function<void()> m_fnDone;	// os::Wizard: close the window

	StepStyle Effective() const
	{
		if( m_eStepStyle != STEPS_AUTO )
			return m_eStepStyle;
		return m_cPages.size() >= 4 ? STEPS_SIDEBAR : STEPS_TOP;
	}
};

WizardView::WizardView( const Rect& cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, nFlags )
{
	m = new Private;
	m->m_pcSteps = new StepIndicator( Rect(), "wizard_steps" );
	m->m_pcSteps->SetClickable( true );
	// Drawn over the sidebar or the window
	m->m_pcSteps->SetFlags( ( m->m_pcSteps->GetFlags() | WID_TRANSPARENT ) & ~WID_CLEAR_BACKGROUND );
	m->m_pcSteps->on_step_clicked( [this]( int nStep ) { GoBackTo( nStep ); } );
	m->m_pcStack = new StackView( Rect(), "wizard_pages", CF_FOLLOW_NONE );
	m->m_pcTitle = new StringView( Rect(), "wizard_title", "" );
	m->m_pcTitle->SetStyle( StringView::STYLE_TITLE );
	m->m_pcSubtitle = new StringView( Rect(), "wizard_subtitle", "" );
	m->m_pcSubtitle->SetStyle( StringView::STYLE_SECONDARY );
	m->m_pcSubtitle->SetWrap( true );
	m->m_pcMessage = new StringView( Rect(), "wizard_message", "" );
	m->m_pcMessage->SetWrap( true );
	m->m_pcMessage->SetTextColor( Color32_s( 204, 39, 28 ) );
	m->m_pcBack = new Button( Rect(), "wizard_back", "< _Back", NULL );
	m->m_pcNext = new Button( Rect(), "wizard_next", "_Next >", NULL );
	m->m_pcNext->SetStyle( Button::STYLE_ACCENT );
	m->m_pcCancel = new Button( Rect(), "wizard_cancel", "Cancel", NULL );
	m->m_pcBack->on_click( [this]() { Back(); } );
	m->m_pcNext->on_click( [this]() { Next(); } );
	m->m_pcCancel->on_click( [this]() { Cancel(); } );
	View* apcViews[] = { m->m_pcSteps, m->m_pcStack, m->m_pcTitle, m->m_pcSubtitle, m->m_pcMessage,
						 m->m_pcBack, m->m_pcNext, m->m_pcCancel };
	for( size_t i = 0; i < sizeof( apcViews ) / sizeof( apcViews[0] ); ++i )
	{
		apcViews[i]->SetResizeMask( CF_FOLLOW_NONE );
		AddChild( apcViews[i] );
	}
	// The buttons at least 90 wide
	m->m_pcBack->SetExplicitMinSize( Point( 90.0f, SIZE_UNSET ) );
	m->m_pcNext->SetExplicitMinSize( Point( 90.0f, SIZE_UNSET ) );
	m->m_pcCancel->SetExplicitMinSize( Point( 90.0f, SIZE_UNSET ) );
	_Layout();
	_Update();
}

WizardView::~WizardView()
{
	delete m;
}

int WizardView::AddPage( WizardPage* pcPage )
{
	pcPage->m->m_pcWizard = this;
	m->m_cPages.push_back( pcPage );
	m->m_pcStack->AddPage( pcPage );
	m->m_pcSteps->AddStep( pcPage->GetTitle() );
	if( m->m_nCurrent < 0 )
	{
		m->m_nCurrent = 0;
		pcPage->Entered( 1 );
	}
	_Layout();
	_Update();
	return int( m->m_cPages.size() ) - 1;
}

int WizardView::GetPageCount() const { return int( m->m_cPages.size() ); }

WizardPage* WizardView::GetPage( int nIndex ) const
{
	return nIndex >= 0 && nIndex < int( m->m_cPages.size() ) ? m->m_cPages[nIndex] : NULL;
}

int WizardView::GetCurrentPage() const { return m->m_nCurrent; }

void WizardView::SetStepStyle( StepStyle eStyle )
{
	m->m_eStepStyle = eStyle;
	_Layout();
}

WizardView::StepStyle WizardView::GetStepStyle() const { return m->m_eStepStyle; }

void WizardView::SetFinishLabel( const String& cLabel )
{
	m->m_cFinishLabel = cLabel;
	_Update();
}

void WizardView::SetCancelConfirm( const String& cQuestion )
{
	m->m_cCancelConfirm = cQuestion;
}

void WizardView::SetHelp( std::function<void( int nPage )> fnHelp )
{
	m->m_fnHelp = fnHelp;
	if( fnHelp && m->m_pcHelp == NULL )
	{
		m->m_pcHelp = new Button( Rect(), "wizard_help", "_Help", NULL, CF_FOLLOW_NONE );
		m->m_pcHelp->SetExplicitMinSize( Point( 90.0f, SIZE_UNSET ) );
		m->m_pcHelp->on_click( [this]() { if( m->m_fnHelp ) m->m_fnHelp( m->m_nCurrent ); } );
		AddChild( m->m_pcHelp );
	}
	else if( !fnHelp && m->m_pcHelp != NULL )
	{
		RemoveChild( m->m_pcHelp );
		delete m->m_pcHelp;
		m->m_pcHelp = NULL;
	}
	_Layout();
}

bool WizardView::IsWaiting() const { return m->m_bWaiting; }
StepIndicator* WizardView::GetStepIndicator() const { return m->m_pcSteps; }
StackView* WizardView::GetStackView() const { return m->m_pcStack; }

void WizardView::Next()
{
	WizardPage* pcPage = GetPage( m->m_nCurrent );
	if( m->m_bWaiting || pcPage == NULL || !pcPage->IsComplete() )
		return;
	if( !pcPage->Leaving( 1 ) )
		return;
	m->m_bFailed = false;
	m->m_cError = "";
	StepResult eResult = STEP_CONTINUE;
	std::vector<std::pair<HandlerId, std::function<StepResult( int )> > > cHandlers = m->m_cNext;
	for( size_t i = 0; i < cHandlers.size(); ++i )
	{
		StepResult e = cHandlers[i].second( m->m_nCurrent );
		if( e == STEP_STAY )
		{
			eResult = STEP_STAY;
			break;
		}
		if( e == STEP_WAIT )
			eResult = STEP_WAIT;
	}
	if( eResult == STEP_STAY )
	{
		_Update();
		return;
	}
	if( eResult == STEP_WAIT )
	{
		m->m_bWaiting = true;
		m->m_pcNext->SetBusy( true );
		_Update();
		return;
	}
	_Advance();
}

// On from the current page: to the one it names, or the next; or finish
void WizardView::_Advance()
{
	WizardPage* pcPage = GetPage( m->m_nCurrent );
	if( pcPage == NULL )
		return;
	if( m->m_nCurrent == GetPageCount() - 1 )
	{
		m->m_pcSteps->SetStepState( m->m_nCurrent, StepIndicator::STEP_DONE );
		std::function<void()> fnDone = m->m_fnDone;
		m->m_cFinished();
		if( fnDone )
			fnDone();
		return;
	}
	int nTarget = pcPage->NextPage();
	if( nTarget < 0 || nTarget >= GetPageCount() )
		nTarget = m->m_nCurrent + 1;
	m->m_cHistory.push_back( m->m_nCurrent );
	_GoTo( nTarget, 1 );
}

void WizardView::Back()
{
	WizardPage* pcPage = GetPage( m->m_nCurrent );
	if( m->m_bWaiting || pcPage == NULL || m->m_cHistory.empty() )
		return;
	if( !pcPage->Leaving( -1 ) )
		return;
	const int nTarget = m->m_cHistory.back();
	m->m_cHistory.pop_back();
	_GoTo( nTarget, -1 );
}

bool WizardView::GoBackTo( int nPage )
{
	std::vector<int>::iterator i = std::find( m->m_cHistory.begin(), m->m_cHistory.end(), nPage );
	WizardPage* pcPage = GetPage( m->m_nCurrent );
	if( m->m_bWaiting || i == m->m_cHistory.end() || pcPage == NULL || !pcPage->Leaving( -1 ) )
		return false;
	m->m_cHistory.erase( i, m->m_cHistory.end() );
	_GoTo( nPage, -1 );
	return true;
}

void WizardView::_GoTo( int nPage, int nDirection )
{
	const int nFrom = m->m_nCurrent;
	m->m_bFailed = false;
	m->m_cError = "";
	m->m_nCurrent = nPage;
	m->m_pcStack->ShowPage( nPage, StackView::TRANSITION_SLIDE, nDirection );
	m->m_cPages[nPage]->Entered( nDirection );
	_Update();
	m->m_cChanged( nFrom, nPage );
}

void WizardView::Proceed()
{
	if( !m->m_bWaiting )
		return;
	m->m_bWaiting = false;
	m->m_pcNext->FinishBusy( true );
	_Advance();
}

void WizardView::Fail( const String& cMessage )
{
	if( m->m_bWaiting )
	{
		m->m_bWaiting = false;
		m->m_pcNext->FinishBusy( false );
	}
	m->m_bFailed = true;
	m->m_cError = cMessage;
	_Update();
	if( GetWindow() != NULL && cMessage.size() > 0 )
		animate( m->m_pcMessage ).shake();
}

void WizardView::Cancel()
{
	if( m->m_cCancelConfirm.size() > 0 && GetWindow() != NULL )
	{
		Alert* pcAlert = new Alert( "Cancel", m->m_cCancelConfirm, Alert::ALERT_QUESTION, 0, "Keep going", "Cancel", NULL );
		pcAlert->SetButtonStyle( 1, Button::STYLE_DESTRUCTIVE );
		pcAlert->Go( new Invoker( new Message( M_CONFIRM_CANCEL ), this ) );
		return;
	}
	_ReallyCancel();
}

void WizardView::_ReallyCancel()
{
	bool bClose = true;
	std::vector<std::pair<HandlerId, std::function<bool()> > > cHandlers = m->m_cCancel;
	for( size_t i = 0; i < cHandlers.size(); ++i )
		if( !cHandlers[i].second() )
			bClose = false;
	if( !bClose )
		return;
	if( m->m_bWaiting )
	{
		m->m_bWaiting = false;
		m->m_pcNext->SetBusy( false );
		_Update();
	}
	if( m->m_fnDone )
		m->m_fnDone();
}

HandlerId WizardView::on_page_changed( std::function<void( int nFrom, int nTo )> fnHandler )
{
	return m->m_cChanged.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

HandlerId WizardView::on_next( std::function<StepResult( int nPage )> fnHandler )
{
	if( !fnHandler )
		return 0;
	m->m_cNext.push_back( std::make_pair( m->m_nNextId, fnHandler ) );
	return m->m_nNextId++;
}

HandlerId WizardView::on_finish( std::function<void()> fnHandler )
{
	return m->m_cFinished.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

HandlerId WizardView::on_cancel( std::function<bool()> fnHandler )
{
	if( !fnHandler )
		return 0;
	m->m_cCancel.push_back( std::make_pair( m->m_nNextId, fnHandler ) );
	return m->m_nNextId++;
}

bool WizardView::remove_handler( HandlerId nId )
{
	for( size_t i = 0; i < m->m_cNext.size(); ++i )
		if( m->m_cNext[i].first == nId )
		{
			m->m_cNext.erase( m->m_cNext.begin() + i );
			return true;
		}
	for( size_t i = 0; i < m->m_cCancel.size(); ++i )
		if( m->m_cCancel[i].first == nId )
		{
			m->m_cCancel.erase( m->m_cCancel.begin() + i );
			return true;
		}
	return m->m_cChanged.Remove( nId ) || m->m_cFinished.Remove( nId ) || View::remove_handler( nId );
}

// The header, the steps and the buttons, as the page and its state are
void WizardView::_Update()
{
	WizardPage* pcPage = GetPage( m->m_nCurrent );
	const bool bLast = m->m_nCurrent == GetPageCount() - 1;
	m->m_pcTitle->SetString( pcPage != NULL ? pcPage->GetTitle() : String() );
	m->m_pcSubtitle->SetString( pcPage != NULL ? pcPage->GetSubtitle() : String() );
	m->m_pcMessage->SetString( m->m_cError );

	const String cNext = bLast ? m->m_cFinishLabel : String( "_Next >" );
	if( m->m_pcNext->GetLabel() != cNext )
		m->m_pcNext->SetLabel( cNext );
	m->m_pcNext->SetEnable( pcPage != NULL && pcPage->IsComplete() );
	m->m_pcBack->SetEnable( !m->m_cHistory.empty() && !m->m_bWaiting );

	for( int i = 0; i < GetPageCount(); ++i )
	{
		m->m_pcSteps->SetStepTitle( i, m->m_cPages[i]->GetTitle() );
		StepIndicator::StepState eState = StepIndicator::STEP_UPCOMING;
		if( i == m->m_nCurrent )
			eState = m->m_bFailed ? StepIndicator::STEP_ERROR : StepIndicator::STEP_CURRENT;
		else if( std::find( m->m_cHistory.begin(), m->m_cHistory.end(), i ) != m->m_cHistory.end() )
			eState = StepIndicator::STEP_DONE;
		m->m_pcSteps->SetStepState( i, eState );
	}
	_Layout();
}

// The parts in a layout: the steps in a sidebar or along the top, the
// header, the message and the page, then the buttons
void WizardView::_Layout()
{
	const StepStyle eStyle = m->Effective();
	m->m_pcSteps->SetOrientation( eStyle == STEPS_SIDEBAR ? VERTICAL : HORIZONTAL );
	Private::Shown( m->m_pcSteps, m->m_bStepsHidden, eStyle != STEPS_NONE );
	Private::Shown( m->m_pcSubtitle, m->m_bSubtitleHidden, m->m_pcSubtitle->GetString().size() > 0 );
	Private::Shown( m->m_pcMessage, m->m_bMessageHidden, m->m_cError.size() > 0 );

	const int nKey = int( eStyle ) * 2 + ( m->m_pcHelp != NULL ? 1 : 0 );
	if( nKey == m->m_nLayoutKey )
	{
		InvalidateLayout();
		// The parts that moved, and those drawn over us, again
		Invalidate( true );
		Flush();
		return;
	}
	m->m_nLayoutKey = nKey;
	m->m_pcSidebarLayout = m->m_pcTopStepsLayout = m->m_pcButtonsLayout = NULL;

	using namespace LayoutBuilder;
	GroupLayout* pcContent = NULL;
	Group<> cRoot( this, VERTICAL, 0.0f );
	if( eStyle == STEPS_SIDEBAR )
	{
		cRoot.AddGroup( HORIZONTAL, 0.0f )
			.AddGroup( VERTICAL, 0.0f, 0.0f )
				.GetLayout( &m->m_pcSidebarLayout )
				.SetInsets( MARGIN / 2.0f, MARGIN, 4.0f, MARGIN )
				.Add( m->m_pcSteps )
			.End()
			.AddGroup( VERTICAL, MARGIN / 2.0f )
				.GetLayout( &pcContent )
			.End()
		.End();
		m->m_pcSidebarLayout->SetExplicitMinSize( Point( SIDEBAR_MIN, SIZE_UNSET ) );
	}
	else
	{
		if( eStyle == STEPS_TOP )
			cRoot.AddGroup( VERTICAL, 0.0f, 0.0f )
				.GetLayout( &m->m_pcTopStepsLayout )
				.SetInsets( MARGIN, MARGIN / 2.0f, MARGIN, 0.0f )
				.Add( m->m_pcSteps )
			.End();
		cRoot.AddGroup( VERTICAL, MARGIN / 2.0f ).GetLayout( &pcContent ).End();
	}
	Group<>( pcContent )
		.SetInsets( MARGIN, MARGIN, MARGIN, MARGIN / 2.0f )
		.AddGroup( VERTICAL, 2.0f, 0.0f )
			.Add( m->m_pcTitle )
			.Add( m->m_pcSubtitle )
		.End()
		.Add( m->m_pcMessage, 0.0f )
		.Add( m->m_pcStack );

	Group<> cButtons( HORIZONTAL, BUTTON_GAP );
	cRoot.Add( cButtons.GetLayout(), 0.0f );
	m->m_pcButtonsLayout = cButtons.GetLayout();
	cButtons.SetInsets( MARGIN, MARGIN - 4.0f, MARGIN, MARGIN - 4.0f );
	if( m->m_pcHelp != NULL )
		cButtons.Add( m->m_pcHelp );
	cButtons.AddGlue()
		.Add( m->m_pcBack )
		.Add( m->m_pcNext )
		.AddStrut( BUTTON_GAP )
		.Add( m->m_pcCancel );
	Invalidate( true );
	Flush();
}

Point WizardView::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	Point c = View::GetPreferredSize( false );
	return Point( std::max( c.x, 480.0f ), std::max( c.y, 320.0f ) );
}

void WizardView::AttachedToWindow()
{
	View::AttachedToWindow();
	GetWindow()->SetDefaultButton( m->m_pcNext );
	GetWindow()->AddShortcut( ShortcutKey( uint32( VK_ESCAPE ) ), this );
	_Layout();
}

void WizardView::DetachedFromWindow()
{
	GetWindow()->RemoveShortcut( ShortcutKey( uint32( VK_ESCAPE ) ) );
	View::DetachedFromWindow();
}

void WizardView::FrameSized( const Point& cDelta )
{
	Invalidate( true );
	View::FrameSized( cDelta );
}

void WizardView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	pcLook->DrawBackground( cGraphics, this, cUpdateRect, 0 );
	const Rect cBounds = GetBounds();
	// The sidebar a step off the background, and lines between the parts
	if( m->m_pcSidebarLayout != NULL )
	{
		const Rect cSidebar = m->m_pcSidebarLayout->GetFrame();
		pcLook->DrawStatusBar( cGraphics, this, Rect( cSidebar.left - 1.0f, cSidebar.top - 1.0f, cSidebar.right, cSidebar.bottom ), 0 );
		pcLook->DrawSeparator( cGraphics, this, Rect( cSidebar.right - 1.0f, cSidebar.top, cSidebar.right + 1.0f, cSidebar.bottom ), VERTICAL, 0 );
	}
	if( m->m_pcTopStepsLayout != NULL )
	{
		const float y = m->m_pcTopStepsLayout->GetFrame().bottom + 1.0f;
		pcLook->DrawSeparator( cGraphics, this, Rect( cBounds.left, y - 1.0f, cBounds.right, y + 1.0f ), HORIZONTAL, 0 );
	}
	if( m->m_pcButtonsLayout != NULL )
	{
		const float y = m->m_pcButtonsLayout->GetFrame().top;
		pcLook->DrawSeparator( cGraphics, this, Rect( cBounds.left, y - 1.0f, cBounds.right, y + 1.0f ), HORIZONTAL, 0 );
	}
}

void WizardView::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( pzString[0] == VK_ESCAPE && pzString[1] == '\0' )
	{
		Cancel();
		return;
	}
	View::KeyDown( pzString, pzRawString, nQualifiers );
}

void WizardView::HandleMessage( Message* pcMessage )
{
	if( pcMessage->GetCode() == M_CONFIRM_CANCEL )
	{
		int32 nWhich = 0;
		if( pcMessage->FindInt32( "which", &nWhich ) == 0 && nWhich == 1 )
			_ReallyCancel();
		return;
	}
	View::HandleMessage( pcMessage );
}

// ------------------------------------------------------------------
// Wizard

class Wizard::Private
{
public:
	WizardView* m_pcView;
	bool m_bClosing;
};

Wizard::Wizard( const Rect& cFrame, const String& cName, const String& cTitle, uint32 nFlags )
	: Window( cFrame, cName, cTitle, nFlags )
{
	m = new Private;
	m->m_bClosing = false;
	m->m_pcView = new WizardView( GetBounds(), "wizard", CF_FOLLOW_ALL );
	m->m_pcView->m->m_fnDone = [this]() {
		m->m_bClosing = true;
		PostMessage( M_QUIT );
	};
	AddChild( m->m_pcView );
}

Wizard::~Wizard()
{
	delete m;
}

WizardView* Wizard::GetView() const { return m->m_pcView; }
int Wizard::AddPage( WizardPage* pcPage ) { return m->m_pcView->AddPage( pcPage ); }
void Wizard::SetStepStyle( WizardView::StepStyle eStyle ) { m->m_pcView->SetStepStyle( eStyle ); }
void Wizard::SetFinishLabel( const String& cLabel ) { m->m_pcView->SetFinishLabel( cLabel ); }
void Wizard::SetCancelConfirm( const String& cQuestion ) { m->m_pcView->SetCancelConfirm( cQuestion ); }
void Wizard::Proceed() { m->m_pcView->Proceed(); }
void Wizard::Fail( const String& cMessage ) { m->m_pcView->Fail( cMessage ); }

HandlerId Wizard::on_page_changed( std::function<void( int nFrom, int nTo )> fnHandler ) { return m->m_pcView->on_page_changed( fnHandler ); }
HandlerId Wizard::on_next( std::function<StepResult( int nPage )> fnHandler ) { return m->m_pcView->on_next( fnHandler ); }
HandlerId Wizard::on_finish( std::function<void()> fnHandler ) { return m->m_pcView->on_finish( fnHandler ); }
HandlerId Wizard::on_cancel( std::function<bool()> fnHandler ) { return m->m_pcView->on_cancel( fnHandler ); }

bool Wizard::OkToQuit()
{
	if( m->m_bClosing )
		return true;
	m->m_pcView->Cancel();
	return false;
}
