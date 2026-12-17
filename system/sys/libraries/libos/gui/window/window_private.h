/*  libos - os::Window internals shared by the files in gui/window/
 *  (split out of window.cpp; see window.cpp for the copyright notice).
 */

#ifndef __F_LIBOS_GUI_WINDOW_PRIVATE_H__
#define __F_LIBOS_GUI_WINDOW_PRIVATE_H__

#include <string.h>
#include <map>
#include <appserver/protocol.h>
#include <gui/window.h>
#include <gui/view.h>
#include <util/locker.h>
#include <util/shortcutkey.h>
#include <gui/actionlist.h>
#include <gui/toolbarhost.h>

using namespace os;


enum
{ FOCUS_STACK_SIZE = 8 };

class TopView:public View
{
	public:
	TopView( const Rect & cFrame, Window * pcWindow );

	virtual void FrameMoved( const Point & cDelta );
	virtual void FrameSized( const Point & cDelta );

	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	
	bool m_bKeyDownRejected;

	private:
	Window * m_pcWindow;
};

enum ShortcutDataFlags {
	SDF_DELETE = 1,
	SDF_MESSAGE = 2,
	SDF_VIEW = 4
};

struct ShortcutData {
	uint32		m_nFlags;
	union {
		Message*	m_pcMessage;
		View*		m_pcView;
	};

	ShortcutData( Message* pcMessage ) {
		m_pcMessage = pcMessage;
		m_nFlags = SDF_DELETE | SDF_MESSAGE;
	}
	ShortcutData( View* pcView ) {
		m_pcView = pcView;
		m_nFlags = SDF_VIEW;
	}
	ShortcutData() {
		m_pcMessage = NULL;
		m_nFlags = 0;
	}
};

typedef std::map<ShortcutKey, ShortcutData> shortcut_map;

class Window::Private
{
      public:
	Private( const String & cTitle ):m_cTitle( cTitle ),m_cRenderLock( "render_lock" )
	{
		m_psRenderPkt = NULL;
		m_nRndBufSize = RENDER_BUFFER_SIZE;
		m_nFlags = 0;
		m_hLayerPort = -1;
		m_hReplyPort = -1;
		m_bIsActive = false;
		m_nButtons = 0;
		m_pcTopView = NULL;
		m_pcLastMouseView = NULL;
		m_nMouseMoveRun = 1;
		m_pcDefaultButton = NULL;
		m_pcDefaultWheelView = NULL;
		m_bDidScrollRect = false;
		m_pcClickView = NULL;
		m_nClickButton = 0;
		m_nClickTime = 0;
		m_nClickCount = 0;
		m_pcIconImage = NULL;
		m_pcMenuBar = NULL;
		m_pcToolBar = NULL;
		for( int i = 0; i < 4; ++i )
		{
			m_apcToolBarHosts[i] = NULL;
			m_abHostHidden[i] = false;
		}
		m_pcStatusBar = NULL;
		m_pcContentView = NULL;
		m_nBarsHidden = 0;
		m_bLayingOutBars = false;
		m_pcFocusBeforeMenu = NULL;
		m_bMenuBarFromActions = false;
		m_pcToolBarActions = NULL;
		m_bActionsChangePosted = false;
		m_bIconSet = false;
		memset( m_apcFocusStack, 0, FOCUS_STACK_SIZE * sizeof( View * ) );
	}

	String m_cTitle;
	BitmapImage* m_pcIconImage;	// SetIcon( Image* )'s pixels, while the appserver uses them
	bool m_bIconSet;		// SetIcon() was called: no application icon
	Menu* m_pcMenuBar;		// The bars, when made; children of the top view
	ToolBar* m_pcToolBar;	// The main one, in the top host
	ToolBarHost* m_apcToolBarHosts[4];	// By alignment: ALIGN_LEFT, RIGHT, TOP, BOTTOM
	bool m_abHostHidden[4];	// We hid them (Show( false ))
	StatusBar* m_pcStatusBar;
	View* m_pcContentView;	// Under the bars: AddChild() puts views here
	uint32 m_nBarsHidden;	// WND_MENUBAR etc. hidden with SetBarsVisible()
	bool m_bLayingOutBars;
	View* m_pcFocusBeforeMenu;	// The focus when a menu bar took it: it gets it back when the bar closes
	ActionList m_cActions;
	bool m_bMenuBarFromActions;	// BuildMenuBar() was called: remade as the actions change
	ActionList* m_pcToolBarActions;	// BuildToolBar()'s, remade likewise
	std::map<Action*, int> m_cActionWatches;	// Change handlers on the window's actions
	bool m_bActionsChangePosted;
	WR_Render_s *m_psRenderPkt;
	uint32 m_nRndBufSize;

	uint32 m_nFlags;
	int m_nMouseMoveRun;
	int32 m_nMouseTransition;
	port_id m_hLayerPort;
	port_id m_hReplyPort;	// We direct replies to us to this port

	bool m_bIsActive;
	uint32 m_nButtons;
	Point m_cMousePos;

	TopView *m_pcTopView;
	View *m_pcLastMouseView;
	View *m_apcFocusStack[FOCUS_STACK_SIZE];
	View *m_pcDefaultButton;
	View *m_pcDefaultWheelView;
	bool m_bIsRunning;
	bool m_bDidScrollRect;
	
	os::Locker m_cRenderLock;

	// Click counting for MouseEvent::nClickCount ("_clicks" in the message)
	View *m_pcClickView;
	int32 m_nClickButton;
	bigtime_t m_nClickTime;
	Point m_cClickPos;
	int32 m_nClickCount;

	int32 CountClick( View *pcView, int32 nButton, bigtime_t nTime, const Point & cScreenPos );

	shortcut_map	m_cShortcuts;

};
#endif // __F_LIBOS_GUI_WINDOW_PRIVATE_H__
