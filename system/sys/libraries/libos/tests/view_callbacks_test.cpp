/*  View's on_*() lambda handlers.  No window is needed: a child view's base
 *  MouseDown()/KeyDown()/... hands the event to its parent's _Deliver*(),
 *  which is the same path Window::DispatchMessage takes.
 *
 *  A View still needs a Font, and a Font needs an os::Application, so these
 *  run under LibosGuiTests (gui_test_main.cpp), which needs the app server.
 */

#include <gtest/gtest.h>

#include <gui/view.h>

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
