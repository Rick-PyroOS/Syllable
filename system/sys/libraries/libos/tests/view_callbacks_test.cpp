/*  View's on_*() lambda handlers.  No window is needed: a child view's base
 *  MouseDown()/KeyDown()/... hands the event to its parent's _Deliver*(),
 *  which is the same path Window::DispatchMessage takes.
 *
 *  A View still needs a Font, and a Font needs an os::Application, so these
 *  run under LibosGuiTests (gui_test_main.cpp), which needs the app server.
 */

#include <gtest/gtest.h>

#include <gui/view.h>
#include <gui/window.h>
#include <util/message.h>

#include <string>

using namespace os;

namespace
{
	// Records which virtuals ran
	class ParentView : public View
	{
	public:
		ParentView() : View( Rect( 0, 0, 99, 99 ), "parent" ) {}
		virtual void MouseDown( const Point & cPos, uint32 nButton ) { cLog += "V"; }
		virtual void KeyDown( const char *pzString, const char *pzRaw, uint32 nQual ) { cLog += "K"; }
		virtual void WheelMoved( const Point & cDelta ) { cLog += "W"; }
		std::string cLog;
	};

	struct Views
	{
		Views()
		{
			pcParent = new ParentView;
			pcChild = new View( Rect( 10, 20, 49, 59 ), "child" );
			pcParent->AddChild( pcChild );
		}
		~Views() { delete pcParent; }
		ParentView *pcParent;
		View *pcChild;
	};
}

TEST( ViewCallbacks, HandlerRunsBeforeVirtual )
{
	Views v;
	Point cGot;
	View *pcGotView = NULL;
	int nClicks = 0;

	v.pcParent->on_mouse_down( [&]( const MouseEvent & e ) {
		v.pcParent->cLog += "H";
		cGot = e.cPosition;
		pcGotView = e.pcView;
		nClicks = e.nClickCount;
	} );
	v.pcChild->MouseDown( Point( 1, 2 ), 1 );	// bubbles to the parent

	EXPECT_EQ( "HV", v.pcParent->cLog );
	EXPECT_EQ( v.pcParent, pcGotView );
	EXPECT_EQ( 11.0f, cGot.x );	// converted to the parent's coordinates
	EXPECT_EQ( 22.0f, cGot.y );
	EXPECT_EQ( 1, nClicks );
}

TEST( ViewCallbacks, AcceptStopsVirtual )
{
	Views v;

	v.pcParent->on_key_down( [&]( const KeyEvent & e ) {
		v.pcParent->cLog += std::string( "H" ) + e.pzString;
		e.Accept();
	} );
	v.pcChild->KeyDown( "a", "a", 0 );
	EXPECT_EQ( "Ha", v.pcParent->cLog );
}

TEST( ViewCallbacks, RemoveHandler )
{
	Views v;

	HandlerId nId = v.pcParent->on_wheel( [&]( const MouseEvent & e ) {
		v.pcParent->cLog += "H";
		EXPECT_EQ( 3.0f, e.cWheelDelta.y );
	} );
	EXPECT_GT( nId, 0 );
	v.pcChild->WheelMoved( Point( 0, 3 ) );
	EXPECT_TRUE( v.pcParent->remove_handler( nId ) );
	EXPECT_FALSE( v.pcParent->remove_handler( nId ) );
	v.pcChild->WheelMoved( Point( 0, 3 ) );
	EXPECT_EQ( "HWW", v.pcParent->cLog );
}

TEST( ViewCallbacks, IdsAreUniqueAcrossEvents )
{
	Views v;
	HandlerId a = v.pcParent->on_mouse_down( []( const MouseEvent & ) {} );
	HandlerId b = v.pcParent->on_key_down( []( const KeyEvent & ) {} );
	HandlerId c = v.pcParent->on_focus_changed( []( const FocusEvent & ) {} );

	EXPECT_NE( a, b );
	EXPECT_NE( b, c );
	EXPECT_TRUE( v.pcParent->remove_handler( b ) );
	v.pcParent->remove_all_handlers();
	EXPECT_FALSE( v.pcParent->remove_handler( a ) );
	EXPECT_FALSE( v.pcParent->remove_handler( c ) );
}

TEST( ViewCallbacks, HandlerCanDeleteTheView )
{
	ParentView *pcParent = new ParentView;
	View *pcChild = new View( Rect( 0, 0, 9, 9 ), "child" );
	bool bRan = false;

	pcParent->AddChild( pcChild );
	pcParent->on_mouse_down( [&]( const MouseEvent & ) {
		bRan = true;
		pcChild->RemoveThis();
		delete pcParent;	// the virtual must not run afterwards
	} );
	pcChild->MouseDown( Point( 0, 0 ), 1 );
	EXPECT_TRUE( bRan );
	delete pcChild;
}

// on_mouse_click(), on_mouse_double_click() and on_right_click() run from
// _DeliverMouseUp(), which a child's MouseUp() reaches in its parent

TEST( ViewCallbacks, ClickOnPrimaryButtonInside )
{
	Views v;
	int nClicks = 0, nDoubles = 0;

	v.pcParent->on_mouse_click( [&]( const MouseEvent & e ) {
		nClicks++;
		EXPECT_EQ( 1u, e.nButton );
	} );
	v.pcParent->on_mouse_double_click( [&]( const MouseEvent & ) { nDoubles++; } );
	v.pcChild->MouseUp( Point( 1, 2 ), 1, NULL );	// (11, 22) in the parent
	EXPECT_EQ( 1, nClicks );
	EXPECT_EQ( 0, nDoubles );	// one click, no window: not a double click
}

TEST( ViewCallbacks, NoClickOutsideOrForOtherButtons )
{
	Views v;
	int nClicks = 0;

	v.pcParent->on_mouse_click( [&]( const MouseEvent & ) { nClicks++; } );
	v.pcChild->MouseUp( Point( 200, 200 ), 1, NULL );	// outside the parent
	v.pcChild->MouseUp( Point( 1, 2 ), 2, NULL );		// the right button
	v.pcChild->MouseUp( Point( 1, 2 ), 3, NULL );		// the middle button
	EXPECT_EQ( 0, nClicks );
}

TEST( ViewCallbacks, RightClickOnButtonTwoInside )
{
	Views v;
	int nRight = 0, nClicks = 0;

	v.pcParent->on_right_click( [&]( const MouseEvent & e ) {
		nRight++;
		EXPECT_EQ( 2u, e.nButton );
	} );
	v.pcParent->on_mouse_click( [&]( const MouseEvent & ) { nClicks++; } );
	v.pcChild->MouseUp( Point( 1, 2 ), 2, NULL );
	EXPECT_EQ( 1, nRight );
	EXPECT_EQ( 0, nClicks );
	v.pcChild->MouseUp( Point( 1, 2 ), 1, NULL );		// not a right click
	v.pcChild->MouseUp( Point( 200, 200 ), 2, NULL );	// outside
	EXPECT_EQ( 1, nRight );
}

// on_mouse_enter() and on_mouse_exit() run from _DeliverMouseMove(), which
// only a window calls: these show one off the screen (a hidden window's
// views are hidden, so the pointer finds none), lock it, and hand it the
// app server's M_MOUSE_MOVED messages
namespace
{
	struct MouseWindow
	{
		MouseWindow()
		{
			pcWindow = new Window( Rect( -1000, -1000, -801, -801 ), "mouse_test", "Mouse test" );
			pcView = new View( Rect( 10, 10, 59, 59 ), "target" );
			pcWindow->AddChild( pcView );
			pcWindow->Show();
			pcWindow->Lock();
		}
		~MouseWindow()
		{
			pcWindow->Unlock();
			pcWindow->Terminate();
		}
		// The pointer moves to cPos, in the view's coordinates
		void MoveTo( const Point & cPos )
		{
			Message cMsg( M_MOUSE_MOVED );
			cMsg.AddPointer( "_widget", pcView->GetParent() );	// the top view, as the app server sends it
			cMsg.AddPoint( "_scr_pos", pcView->ConvertToScreen( cPos ) );
			cMsg.AddInt32( "_buttons", 0 );
			cMsg.AddInt32( "_transit", MOUSE_INSIDE );
			pcWindow->DispatchMessage( &cMsg, pcWindow );
		}
		Window *pcWindow;
		View *pcView;
	};
}

TEST( ViewCallbacks, EnterAndExitRunOnceEach )
{
	MouseWindow w;
	std::string cLog;

	// No on_mouse_move() handler: enter and exit must still run
	w.pcView->on_mouse_enter( [&]( const MouseEvent & e ) {
		cLog += "E";
		EXPECT_EQ( int( MOUSE_ENTERED ), e.nTransit );
	} );
	w.pcView->on_mouse_exit( [&]( const MouseEvent & e ) {
		cLog += "X";
		EXPECT_EQ( int( MOUSE_EXITED ), e.nTransit );
	} );
	w.MoveTo( Point( 5, 5 ) );
	w.MoveTo( Point( 6, 7 ) );		// still inside: no second enter
	w.MoveTo( Point( -5, -5 ) );	// out, still in the window
	w.MoveTo( Point( -6, -7 ) );	// still outside: no second exit
	EXPECT_EQ( "EX", cLog );
}

TEST( ViewCallbacks, EnterAndExitWithMoveHandler )
{
	MouseWindow w;
	std::string cLog;

	w.pcView->on_mouse_move( [&]( const MouseEvent & ) { cLog += "m"; } );
	w.pcView->on_mouse_enter( [&]( const MouseEvent & ) { cLog += "E"; } );
	w.pcView->on_mouse_exit( [&]( const MouseEvent & ) { cLog += "X"; } );
	w.MoveTo( Point( 5, 5 ) );
	w.MoveTo( Point( -5, -5 ) );
	EXPECT_EQ( "EmmX", cLog );	// enter before the move, exit after it
}
