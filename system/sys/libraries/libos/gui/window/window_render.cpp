/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 The Syllable Team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#include <limits.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#include <stdio.h>

#include <atheos/types.h>

#include <appserver/protocol.h>
#include <util/application.h>
#include <util/message.h>
#include <gui/window.h>
#include <gui/bitmap.h>
#include <gui/menu.h>
#include <gui/textfield.h>
#include <gui/exceptions.h>
#include <macros.h>
#include <gui/desktop.h>
#include <gui/tooltip.h>
#include <util/shortcutkey.h>
#include <graphics/graphics.h>


using namespace os;
#include "window_private.h"


/** Flush the windows render queue.
 * \par Description:
 *	When a view is rendering graphics, the render commands is buffered
 *	in the window, and sendt to the appserver in batches to reduce
 *	the overhead of message passing. When the View::Paint() member is
 *	called by the system, the render queue will be automatically flushed
 *	when View::Paint() returnes. If the view however desides to render
 *	anything between paint messages, the render queue must be flushed
 *	manually to execute the rendering.
 * \par Note:
 *	Flush() do not guarantee that the pixels are indead on-screen when it
 *	returns, it only guarantee that the rendering will take place
 *	as soon as possible. If you want to make sure all the pixels is
 *	rendered, you must use Sync() instead.
 * \sa Sync(), Bitmap::Sync(), Bitmap::Flush(), View::Flush(), View::Sync()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::Flush()
{
	m->m_cRenderLock.Lock();
	if( m->m_psRenderPkt->nCount == 0 )
	{
		m->m_cRenderLock.Unlock();
		return;
	}
	m->m_psRenderPkt->hReply = -1;
	if( send_msg( m->m_hLayerPort, WR_RENDER, m->m_psRenderPkt, sizeof( WR_Render_s ) + m->m_nRndBufSize - RENDER_BUFFER_SIZE ) )
	{
		dbprintf( "Error: Window::Flush() failed to send WR_RENDER request to server\n" );
	}
	m->m_psRenderPkt->nCount = 0;
	m->m_nRndBufSize = 0;
	m->m_cRenderLock.Unlock();
}

/** Flush the render queue, and wait til the rendering is done.
 * \par Description:
 *	Sync() will like the Flush() member flush the render queue.
 *	The difference is that Sync() will wait for the appserver to
 *	finnish the rendering and send a reply informing that the
 *	rendering is done. This means that when Sync() returnes you
 *	have a guarante that all the previously issued rendering operations
 *	are indead executed.
 * \par Note:
 *	Sync() is normally not used on normal windows, since it have a higher
 *	overhead than Flush(), and you normally dont need to wait for the
 *	appserver to finnish. It is only useful when the window is attached
 *	to a bitmap, and you want to assure that the rendering indead have
 *	taken place before you start using the bitmap.
 * \sa Flush(), Bitmap::Sync(), Bitmap::Flush(), View::Sync(), View::Flush()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::Sync()
{
	m->m_cRenderLock.Lock();
	m->m_psRenderPkt->hReply = m->m_hReplyPort;
	if( send_msg( m->m_hLayerPort, WR_RENDER, m->m_psRenderPkt, sizeof( WR_Render_s ) + m->m_nRndBufSize - RENDER_BUFFER_SIZE ) == 0 )
	{
		if( get_msg( m->m_hReplyPort, NULL, NULL, 0 ) < 0 )
		{
			dbprintf( "Error: Window::Sync() failed to get reply\n" );
		}
	}
	m->m_psRenderPkt->nCount = 0;
	m->m_nRndBufSize = 0;
	m->m_cRenderLock.Unlock();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void *Window::_AllocRenderCmd( uint32 nCmd, const View * pcView, uint32 nSize )
{
	void *pObj = NULL;
	
	m->m_cRenderLock.Lock();
	
	if( nSize <= RENDER_BUFFER_SIZE )
	{
		if( m->m_nRndBufSize + nSize > RENDER_BUFFER_SIZE )
		{
			Flush();
		}
		pObj = ( void * )&m->m_psRenderPkt->aBuffer[m->m_nRndBufSize];

		GRndHeader_s *psHdr = ( GRndHeader_s * ) pObj;

		psHdr->nSize = nSize;
		psHdr->nCmd = nCmd;
		psHdr->hViewToken = pcView->_GetHandle();

		m->m_psRenderPkt->nCount++;
		m->m_nRndBufSize += nSize;

		if( nCmd == DRC_COPY_RECT )
		{
			m->m_bDidScrollRect = true;
		}
	}
	else
	{
		dbprintf( "Error: View::_AllocRenderCmd() packet to big!\n" );
	}
	return ( pObj );
}

void Window::_PutRenderCmd()
{
	m->m_cRenderLock.Unlock();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
//      Send a delete request to the appserver to get rid of the server
//      part of a view object. When the object is deleted on the server
//      we ask the Looper to copy all unread messages into the internal
//      message queue and then filter out all messages that was targeted
//      to the delete view.
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Window::_DeleteViewFromServer( View * pcView )
{
	Sync();
	if( pcView != m->m_pcTopView )
	{
		Message cReq( WR_DELETE_VIEW );

		cReq.AddInt32( "top_view", m->m_pcTopView->_GetHandle() );
		cReq.AddInt32( "handle", pcView->_GetHandle() );

		if( Messenger( m->m_hLayerPort ).SendMessage( &cReq ) < 0 )
		{
			dbprintf( "Error: Window::_DeleteViewFromServer() failed to send message to server\n" );
		}
	}

	SpoolMessages();	// Copy all messages from the message port to the message queue.
	MessageQueue *pcQueue = GetMessageQueue();
	MessageQueue cTmp;
	Message *pcMsg;

	pcQueue->Lock();

	while( ( pcMsg = pcQueue->NextMessage() ) != NULL )
	{
		View *pcTmpView;

		if( pcMsg->FindPointer( "_widget", ( void ** )&pcTmpView ) == 0 && pcTmpView == pcView )
		{
			if( pcMsg->GetCode() == M_PAINT )
				send_msg( m->m_hLayerPort, WR_PAINT_FINISHED, NULL, 0 );
			delete pcMsg;
		}
		else
		{
			cTmp.AddMessage( pcMsg );
		}
	}
	while( ( pcMsg = cTmp.NextMessage() ) != NULL )
	{
		pcQueue->AddMessage( pcMsg );
	}
	pcQueue->Unlock();
}

Point Window::_GetPenPosition( int nViewHandle )
{
	WR_GetPenPosition_s sReq;
	WR_GetPenPositionReply_s sReply;

	sReq.m_hTopView = m->m_pcTopView->_GetHandle();
	sReq.m_hReply = m->m_hReplyPort;
	sReq.m_hViewHandle = nViewHandle;

	if( send_msg( m->m_hLayerPort, WR_GET_PEN_POSITION, &sReq, sizeof( sReq ) ) == 0 )
	{
		if( get_msg( m->m_hReplyPort, NULL, &sReply, sizeof( sReply ) ) < 0 )
		{
			dbprintf( "Error: Window::_GetPenPosition() failed to get reply\n" );
		}
	}
	else
	{
		dbprintf( "Error: Window::_GetPenPosition() failed to send request to server\n" );
	}
	return ( sReply.m_cPos );
}
