/*
 * Rounded: demo of a borderless window with rounded corners, for testing the
 * appserver's window shapes.  Drag it with the left button.  Click the right
 * button or press Escape to quit.  Put it over wallpaper and other windows,
 * and look at what shows in the corners: Window::SetCornerRadius() has the
 * appserver antialias them over whatever is below.
 */

#include <gui/view.h>
#include <gui/window.h>
#include <graphics/graphics.h>
#include <util/application.h>
#include <util/message.h>

using namespace os;

enum { WIDTH = 360, HEIGHT = 110, RADIUS = 18 };

class RoundedView : public View
{
public:
	RoundedView( const Rect & cFrame ) : View( cFrame, "rounded_view", CF_FOLLOW_ALL, WID_WILL_DRAW )
	{
		m_bDragging = false;
	}

	void AttachedToWindow()
	{
		MakeFocus( true );
	}


	void Paint( const Rect & cUpdateRect, graphics::Graphics & cGraphics )
	{
		using namespace graphics;

		FillStyleSolid cLower( Colour( 46 / 255.0, 92 / 255.0, 150 / 255.0 ) );
		cGraphics.SetFillStyle( cLower );
		cGraphics.FillRectangle( GetBounds() );
		FillStyleSolid cUpper( Colour( 66 / 255.0, 122 / 255.0, 186 / 255.0 ) );
		cGraphics.SetFillStyle( cUpper );
		cGraphics.FillRectangle( Rect( 0, 0, WIDTH - 1, HEIGHT / 2 ) );

		PenStyle cWhite( Colour( 1.0, 1.0, 1.0 ) );
		cGraphics.SetPen( cWhite );
		cGraphics.DrawText( Rect( 28, 20, WIDTH - 1, 44 ), "Rounded window, SetCornerRadius( 18 )",
				    TEXTLAYOUT_ALIGN_LEFT, false, TEXTLAYOUT_ALIGN_MIDDLE );
		cGraphics.DrawText( Rect( 28, 64, WIDTH - 1, 88 ), "Left drag moves. Right click or Esc quits.",
				    TEXTLAYOUT_ALIGN_LEFT, false, TEXTLAYOUT_ALIGN_MIDDLE );
	}

	void MouseDown( const Point & cPosition, uint32 nButtons )
	{
		if( nButtons == 2 )
		{
			Application::GetInstance()->PostMessage( M_QUIT );
			return;
		}
		m_bDragging = true;
		m_cGrab = cPosition;
		MakeFocus( true );
	}

	void MouseUp( const Point & cPosition, uint32 nButtons, Message * pcData )
	{
		m_bDragging = false;
	}

	void MouseMove( const Point & cNewPos, int nCode, uint32 nButtons, Message * pcData )
	{
		if( m_bDragging )
		{
			GetWindow()->MoveBy( cNewPos - m_cGrab );
			/* Window::MoveBy() only queues the move; unlike SetFrame() it doesn't flush */
			GetWindow()->Flush();
		}
	}

	void KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
	{
		if( pzString[0] == 27 )
		{
			Application::GetInstance()->PostMessage( M_QUIT );
		}
	}

private:
	bool m_bDragging;
	Point m_cGrab;
};

class RoundedWindow : public Window
{
public:
	RoundedWindow( const Rect & cFrame ) : Window( cFrame, "rounded", "Rounded", WND_NO_BORDER )
	{
		AddChild( new RoundedView( GetBounds() ) );

		// The appserver keeps the shape and the antialiased edge
		SetCornerRadius( RADIUS );
	}

	bool OkToQuit()
	{
		Application::GetInstance()->PostMessage( M_QUIT );
		return false;
	}
};

int main()
{
	Application *pcApp = new Application( "application/x-vnd.syllable-Rounded" );

	RoundedWindow *pcWindow = new RoundedWindow( Rect( 200, 150, 200 + WIDTH - 1, 150 + HEIGHT - 1 ) );

	pcWindow->Show();
	pcWindow->MakeFocus();
	pcApp->Run();
	return 0;
}
