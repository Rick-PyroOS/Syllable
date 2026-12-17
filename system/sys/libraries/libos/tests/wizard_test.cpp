// The wizard's parts: a StackView's pages, a StepIndicator's states, and
// a WizardView's moves (Next, Back, branches, checks, waiting, failing,
// finishing and cancelling)

#include <gtest/gtest.h>
#include "test_util.h"

#include <gui/stackview.h>
#include <gui/stepindicator.h>
#include <gui/wizard.h>
#include <util/application.h>

using namespace os;

namespace {

class TestPage : public WizardPage
{
public:
	TestPage( const char* pzName ) : WizardPage( pzName, pzName ) {}
	int m_nNext = -1;
	bool m_bLeave = true;
	int m_nEntered = 0;
	int m_nLastDirection = 0;
	virtual int NextPage() { return m_nNext; }
	virtual bool Leaving( int ) { return m_bLeave; }
	virtual void Entered( int nDirection ) { m_nEntered++; m_nLastDirection = nDirection; }
};

}

TEST( Wizard, StackViewShowsOnePage )
{
	StackView* pcStack = new StackView( Rect( 0, 0, 199, 99 ), "stack" );
	int nFrom = -2, nTo = -2;
	pcStack->on_page_changed( [&]( int f, int t ) { nFrom = f; nTo = t; } );
	View* pcA = new View( Rect(), "a" );
	View* pcB = new View( Rect(), "b" );
	View* pcC = new View( Rect(), "c" );
	EXPECT_EQ( 0, pcStack->AddPage( pcA ) );
	EXPECT_EQ( -1, nFrom );
	EXPECT_EQ( 0, nTo );
	pcStack->AddPage( pcB );
	pcStack->AddPage( pcC );
	EXPECT_EQ( 3, pcStack->GetPageCount() );
	EXPECT_EQ( pcA, pcStack->GetCurrentView() );
	EXPECT_EQ( pcStack->GetBounds(), pcC->GetFrame() );

	pcStack->ShowPage( 2, StackView::TRANSITION_SLIDE );
	EXPECT_EQ( 2, pcStack->GetCurrentPage() );
	EXPECT_EQ( 0, nFrom );
	EXPECT_EQ( 2, nTo );
	EXPECT_EQ( 1, pcStack->IndexOf( pcB ) );

	EXPECT_EQ( pcC, pcStack->RemovePage( 2 ) );
	EXPECT_EQ( 1, pcStack->GetCurrentPage() );
	delete pcC;
	delete pcStack;
}

TEST( Wizard, StepIndicatorStates )
{
	StepIndicator* pcSteps = new StepIndicator( Rect( 0, 0, 399, 59 ), "steps" );
	for( int i = 0; i < 4; ++i )
		pcSteps->AddStep( String().Format( "Step %d", i + 1 ) );
	EXPECT_EQ( StepIndicator::STEP_CURRENT, pcSteps->GetStepState( 0 ) );
	pcSteps->SetStepState( 1, StepIndicator::STEP_ERROR );
	pcSteps->SetCurrent( 2 );
	EXPECT_EQ( StepIndicator::STEP_DONE, pcSteps->GetStepState( 0 ) );
	EXPECT_EQ( StepIndicator::STEP_ERROR, pcSteps->GetStepState( 1 ) );
	EXPECT_EQ( StepIndicator::STEP_CURRENT, pcSteps->GetStepState( 2 ) );
	EXPECT_EQ( StepIndicator::STEP_UPCOMING, pcSteps->GetStepState( 3 ) );
	// Steps go across, left to right; a vertical one goes down
	EXPECT_LT( pcSteps->GetStepFrame( 0 ).right, pcSteps->GetStepFrame( 1 ).left );
	pcSteps->SetOrientation( VERTICAL );
	EXPECT_LT( pcSteps->GetStepFrame( 0 ).bottom, pcSteps->GetStepFrame( 1 ).top );
	EXPECT_GT( pcSteps->GetPreferredSize( false ).y, pcSteps->GetPreferredSize( false ).x );
	delete pcSteps;
}

TEST( Wizard, NextBackBranchesAndChecks )
{
	WizardView* pcWizard = new WizardView( Rect( 0, 0, 599, 399 ), "wizard" );
	TestPage* apcPages[4];
	for( int i = 0; i < 4; ++i )
	{
		apcPages[i] = new TestPage( String().Format( "p%d", i ).c_str() );
		pcWizard->AddPage( apcPages[i] );
	}
	EXPECT_EQ( 0, pcWizard->GetCurrentPage() );
	EXPECT_EQ( 1, apcPages[0]->m_nEntered );
	EXPECT_EQ( pcWizard, apcPages[0]->GetWizard() );

	// Not complete, or vetoed: it stays
	apcPages[0]->SetComplete( false );
	pcWizard->Next();
	EXPECT_EQ( 0, pcWizard->GetCurrentPage() );
	apcPages[0]->SetComplete( true );
	apcPages[0]->m_bLeave = false;
	pcWizard->Next();
	EXPECT_EQ( 0, pcWizard->GetCurrentPage() );
	apcPages[0]->m_bLeave = true;

	// A branch past page 2, and Back the way it came
	apcPages[0]->m_nNext = 2;
	int nFrom = -1, nTo = -1;
	pcWizard->on_page_changed( [&]( int f, int t ) { nFrom = f; nTo = t; } );
	pcWizard->Next();
	EXPECT_EQ( 2, pcWizard->GetCurrentPage() );
	EXPECT_EQ( 0, nFrom );
	EXPECT_EQ( 2, nTo );
	EXPECT_EQ( 1, apcPages[2]->m_nLastDirection );
	EXPECT_EQ( StepIndicator::STEP_DONE, pcWizard->GetStepIndicator()->GetStepState( 0 ) );
	EXPECT_EQ( StepIndicator::STEP_UPCOMING, pcWizard->GetStepIndicator()->GetStepState( 1 ) );
	pcWizard->Back();
	EXPECT_EQ( 0, pcWizard->GetCurrentPage() );
	EXPECT_EQ( -1, apcPages[0]->m_nLastDirection );

	// on_next can keep it
	bool bStay = true;
	pcWizard->on_next( [&]( int ) { return bStay ? STEP_STAY : STEP_CONTINUE; } );
	pcWizard->Next();
	EXPECT_EQ( 0, pcWizard->GetCurrentPage() );
	bStay = false;
	pcWizard->Next();
	pcWizard->Next();
	EXPECT_EQ( 3, pcWizard->GetCurrentPage() );

	// Clicking a done step goes back to it
	EXPECT_TRUE( pcWizard->GoBackTo( 0 ) );
	EXPECT_EQ( 0, pcWizard->GetCurrentPage() );
	EXPECT_FALSE( pcWizard->GoBackTo( 3 ) );
	delete pcWizard;
}

TEST( Wizard, WaitingFailingFinishingCancelling )
{
	WizardView* pcWizard = new WizardView( Rect( 0, 0, 599, 399 ), "wizard" );
	pcWizard->AddPage( new TestPage( "a" ) );
	pcWizard->AddPage( new TestPage( "b" ) );
	int nFinished = 0, nCancelled = 0;
	bool bAllowCancel = false;
	pcWizard->on_finish( [&]() { nFinished++; } );
	pcWizard->on_cancel( [&]() { nCancelled++; return bAllowCancel; } );
	pcWizard->on_next( []( int nPage ) { return nPage == 0 ? STEP_WAIT : STEP_CONTINUE; } );

	// Waiting: Next and Back do nothing until it proceeds or fails
	pcWizard->Next();
	EXPECT_TRUE( pcWizard->IsWaiting() );
	pcWizard->Next();
	EXPECT_EQ( 0, pcWizard->GetCurrentPage() );
	pcWizard->Fail( "No answer" );
	EXPECT_FALSE( pcWizard->IsWaiting() );
	EXPECT_EQ( 0, pcWizard->GetCurrentPage() );
	EXPECT_EQ( StepIndicator::STEP_ERROR, pcWizard->GetStepIndicator()->GetStepState( 0 ) );

	pcWizard->Next();
	EXPECT_TRUE( pcWizard->IsWaiting() );
	pcWizard->Proceed();
	EXPECT_FALSE( pcWizard->IsWaiting() );
	EXPECT_EQ( 1, pcWizard->GetCurrentPage() );
	EXPECT_EQ( StepIndicator::STEP_DONE, pcWizard->GetStepIndicator()->GetStepState( 0 ) );

	// Next on the last page is Finish
	pcWizard->Next();
	EXPECT_EQ( 1, nFinished );

	// A cancel handler can say no
	pcWizard->Cancel();
	EXPECT_EQ( 1, nCancelled );
	bAllowCancel = true;
	pcWizard->Cancel();
	EXPECT_EQ( 2, nCancelled );
	delete pcWizard;
}
