/*  View::Show(): nested hides, and Show( true ) on a view that is not
 *  hidden doing nothing (it used to push the hide count below zero, which
 *  left the view hidden for IsVisible() and for the app server).
 *
 *  Runs under LibosGuiTests (gui_test_main.cpp): views need the app server.
 */

#include <gtest/gtest.h>

#include <gui/view.h>
#include <gui/window.h>
#include <graphics/graphics.h>
#include <util/message.h>
#include <atheos/time.h>
#include <atheos/threads.h>

#include <string>

using namespace os;

TEST( ViewShow, ShowOnAVisibleViewDoesNothing )
{
	View cView( Rect( 0, 0, 9, 9 ), "view" );
	EXPECT_TRUE( cView.IsVisible() );
	cView.Show( true );
	cView.Show( true );
	EXPECT_TRUE( cView.IsVisible() );
	// One hide still hides, and one show undoes it
	cView.Show( false );
	EXPECT_FALSE( cView.IsVisible() );
	cView.Show( true );
	EXPECT_TRUE( cView.IsVisible() );
}

TEST( ViewShow, HidesNest )
{
	View cView( Rect( 0, 0, 9, 9 ), "view" );
	cView.Show( false );
	cView.Show( false );
	cView.Show( true );
	EXPECT_FALSE( cView.IsVisible() );
	cView.Show( true );
	EXPECT_TRUE( cView.IsVisible() );
	cView.Show( true );		// One too many: no effect
	cView.Show( false );
	EXPECT_FALSE( cView.IsVisible() );
	cView.Show( true );
	EXPECT_TRUE( cView.IsVisible() );
}

TEST( ViewShow, ShowCanNotUndoAParentsHide )
{
	View* pcParent = new View( Rect( 0, 0, 99, 99 ), "parent" );
	View* pcChild = new View( Rect( 10, 10, 19, 19 ), "child" );
	pcParent->AddChild( pcChild );
	pcParent->Show( false );
	EXPECT_FALSE( pcChild->IsVisible() );
	pcChild->Show( true );			// Not the child's hide
	EXPECT_FALSE( pcChild->IsVisible() );
	pcParent->Show( true );
	EXPECT_TRUE( pcChild->IsVisible() );
	EXPECT_TRUE( pcParent->IsVisible() );
	delete pcParent;
}

namespace
{
	class PaintCounter : public View
	{
	public:
		PaintCounter() : View( Rect( 10, 10, 59, 59 ), "counter" ), nPaints( 0 ) {}
		virtual void Paint( const Rect& cUpdate, graphics::Graphics& cGraphics )
		{
			++nPaints;
			cGraphics.FillRectangle( GetBounds() );
		}
		volatile int nPaints;
	};
}

// In a window: the view still draws (so the app server has it shown too)
// and the pointer still finds it
TEST( ViewShow, TwiceShownViewDrawsAndGetsTheMouse )
{
	Window* pcWindow = new Window( Rect( 20, 20, 119, 119 ), "show_test", "Show test" );
	PaintCounter* pcView = new PaintCounter;
	pcWindow->AddChild( pcView );
	pcWindow->Show();

	pcWindow->Lock();
	pcView->Show( true );
	pcView->Show( true );
	EXPECT_TRUE( pcView->IsVisible() );
	EXPECT_EQ( pcView, pcView->GetParent()->GetChildAt( Point( 20, 20 ) ) );
	pcView->nPaints = 0;
	pcView->Invalidate();
	pcView->Sync();
	pcWindow->Unlock();

	// The app server sends the paint to the window's thread
	for( int i = 0; i < 100 && pcView->nPaints == 0; ++i )
		snooze( 20000 );
	EXPECT_GT( pcView->nPaints, 0 );

	// And a pointer over it reaches it
	pcWindow->Lock();
	std::string cLog;
	pcView->on_mouse_enter( [&]( const MouseEvent& ) { cLog += "E"; } );
	Message cMsg( M_MOUSE_MOVED );
	cMsg.AddPointer( "_widget", pcView->GetParent() );
	cMsg.AddPoint( "_scr_pos", pcView->ConvertToScreen( Point( 5, 5 ) ) );
	cMsg.AddInt32( "_buttons", 0 );
	cMsg.AddInt32( "_transit", MOUSE_INSIDE );
	pcWindow->DispatchMessage( &cMsg, pcWindow );
	EXPECT_EQ( "E", cLog );
	pcWindow->Unlock();
	pcWindow->Terminate();
}

/* Window::Start() runs a window without showing it (the tooltip window).
 * It unlocked the window once more than the constructor had locked it,
 * which left the lock open to two threads at once: a thread showing a tip
 * and the tip window's own thread then both took the tip's content apart. */
namespace
{
struct LockTry
{
	Window* pcWindow;
	status_t nResult;
};

int32 try_lock( void* pData )
{
	LockTry* psTry = static_cast<LockTry*>( pData );
	psTry->nResult = psTry->pcWindow->Lock( 200000 );
	if( psTry->nResult == 0 )
		psTry->pcWindow->Unlock();
	return 0;
}
}

TEST( WindowStart, StartedWindowLocksForOneThreadAtATime )
{
	Window* pcWindow = new Window( Rect( 20, 20, 59, 59 ), "start_test", "Start test" );
	pcWindow->Start();
	ASSERT_EQ( 0, pcWindow->Lock() );

	LockTry sTry = { pcWindow, 0 };
	thread_id hThread = spawn_thread( "lock_try", ( void* )try_lock, NORMAL_PRIORITY, 0, &sTry );
	ASSERT_GE( hThread, 0 );
	resume_thread( hThread );
	wait_for_thread( hThread );
	EXPECT_LT( sTry.nResult, 0 );	// Held here, so it timed out

	pcWindow->Unlock();
	pcWindow->Terminate();
}
