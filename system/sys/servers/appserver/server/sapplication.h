#ifndef __F_APPLICATION_H__
#define __F_APPLICATION_H__

/*
 *  The AtheOS application server
 *  Copyright (C) 1999  Kurt Skauen
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include "cursors.h"
#include <util/locker.h>

#include <set>
#include <string>
#include <vector>

class SrvWindow;
class FontNode;
class SrvBitmap;
class SrvSprite;
class SFontInstance;

namespace os {
    class Messenger;
}

class SrvApplication
{
public:
    SrvApplication( const char* pzName, proc_id hOwner, port_id hEventPort );
    ~SrvApplication();
    static SrvApplication*	FindApp( proc_id hProc );
	static SrvApplication*	GetFirstApp() { return( s_pcFirstApp ); }
	SrvApplication*			GetNextApp() { return( m_pcNext ); }
	static void 			LockAppList() { s_cAppListLock.Lock(); }
	static void				UnlockAppList() { s_cAppListLock.Unlock(); }
	std::string  GetName()  { return( m_cName ); }
    void		 Lock() 	{ m_cLocker.Lock(); }
    void		 Unlock()	{ m_cLocker.Unlock(); }
    bool		 IsLocked()	{ return( m_cLocker.IsLocked() ); }
	bool		 IsClosing() { return( m_bClosing ); }
	void		 SetClosing( bool bClosing ) { m_bClosing = bClosing; }
	/* An APP_SERVER application: logging out (CloseWindows()) leaves it */
	bool		 IsServer() { return( m_bServer ); }
	void		 SetServer( bool bServer ) { m_bServer = bServer; }
    port_id		 GetReqPort() const { return( m_hReqPort ); }
    proc_id		 GetOwner() const { return( m_hOwner ); }
    FontNode*	 GetFont( uint32 nID );
    void	PostUsrMessage( os::Message* pcMsg );
    static void ReplaceDecorators();
    static void NotifyWindowFontChanged( bool bToolWindow );
    static void NotifyColorCfgChanged();
    static void RepaintAll();	// every window and its decoration (after a colour theme change)
    static void SetCursor( os::mouse_ptr_mode eMode, const os::IPoint& cHotSpot, const void* pImage, int nWidth, int nHeight );
    static void RestoreCursor();
    /* A border cursor (wndborder.cpp): the theme's, else the built-in one */
    static void SetCursor( cursor_id eId );
    /* The theme changed: drop its rasterised cursors, and redraw the
       default arrow if it's the one showing */
    static void ThemeCursorsChanged();
    /* The newest showing WND_MODAL window of this app that blocks pcWindow
       (see SrvWindow::GetModalBlocker()), or NULL. Call with the layer gate held. */
    SrvWindow*	FindModalBlocker( const SrvWindow* pcWindow );
    
private:
    void CreateBitmap( port_id hReply, int nWidth, int nHeight, os::color_space eColorSpc, uint32 nFlags );
    void CloneBitmap( port_id hReply, int hHandle );
    void DeleteBitmap( int hHandle );

    static SrvApplication* s_pcFirstApp;
    static os::Locker	   s_cAppListLock;
  
    static uint32	Entry( void* pData );
    void	DispatchMessage( os::Message* pcReq );
    bool	DispatchMessage( const void* pMsg, int nCode );
    void	Loop();

    void	AddWindow( SrvWindow* pcWnd );
    void	RemoveWindow( SrvWindow* pcWnd );

    std::string			m_cName;
    SrvApplication*		m_pcNext;
    thread_id			m_hThread;
    proc_id				m_hOwner;
    os::Locker			m_cLocker;
    os::Locker			m_cFontLock;
    port_id				m_hReqPort;
    os::Messenger*		m_pcAppTarget;
	bool				m_bClosing;
	bool				m_bServer;

    struct Cursor
    {
	void*				m_pImage;
	os::IPoint			m_cSize;
	os::mouse_ptr_mode	m_eMode;
	os::IPoint			m_cHotSpot;
	SrvApplication*		m_pcOwner;
    };

    static std::vector<Cursor*> s_cCursorStack;
    static bool			s_bBorderCursor;
    std::set<SrvBitmap*> m_cBitmaps;
    std::set<SrvWindow*>  m_cWindows;
    std::set<FontNode*>   m_cFonts;
    std::set<SrvSprite*>  m_cSprites;
};

SrvApplication* get_active_app();

#endif // __F_ATHEOS_GUI_H__
