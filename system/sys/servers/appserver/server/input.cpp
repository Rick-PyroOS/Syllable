
/*
 *  The AtheOS application server
 *  Copyright (C) 1999 - 2001 Kurt Skauen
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

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

#include <atheos/time.h>
#include <atheos/kernel.h>

#include "inputnode.h"
#include "server.h"
#include "layer.h"
#include "swindow.h"
#include "keyboard.h"
#include "bitmap.h"
#include "config.h"

#include <util/message.h>

using namespace os;

MessageQueue InputNode::s_cEventQueue;
Point InputNode::s_cMousePos( 0, 0 );
uint32 InputNode::s_nMouseButtons = 0;
atomic_t InputNode::s_nMouseMoveEventCount = ATOMIC_INIT(0);

static thread_id g_hEventThread = -1;

void InputNode::SetMousePos( const Point & cPos )
{
//    if ( cPos != s_cMousePos ) {
	Message *pcEvent = new Message( M_MOUSE_MOVED );

	pcEvent->AddPoint( "delta_move", cPos - s_cMousePos );
	_EnqueueEvent( pcEvent );
//    }
}

Point InputNode::GetMousePos()
{
	return ( s_cMousePos );
}

uint32 InputNode::GetMouseButtons()
{
	return ( s_nMouseButtons );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void InputNode::EnqueueInputServerEvent( Message * pcEvent )
{
	_EnqueueEvent( pcEvent );
}

/* The input server has already swapped the buttons and applied the mouse
   speed and acceleration; SetMousePos()'s moves are exact */
void InputNode::_EnqueueEvent( Message * pcEvent )
{
	int32 nButton = 0;
	bigtime_t nTimestamp;

	s_cEventQueue.Lock();

	/* Key events from the input server carry its qualifiers */
	int32 nQualifiers;
	if( pcEvent->FindInt32( "_qualifiers", &nQualifiers ) != 0 )
		pcEvent->AddInt32( "_qualifiers", GetQualifiers() );
	/* The input server stamps its events when it sends them */
	if( pcEvent->FindInt64( "_timestamp", &nTimestamp ) != 0 )
		pcEvent->AddInt64( "_timestamp", get_system_time() );

	switch ( pcEvent->GetCode() )
	{
	case M_MOUSE_DOWN:
		if( pcEvent->FindInt32( "_button", &nButton ) == 0 )
			s_nMouseButtons |= 1 << ( nButton - 1 );
		break;
	case M_MOUSE_UP:
		if( pcEvent->FindInt32( "_button", &nButton ) == 0 )
			s_nMouseButtons &= ~( 1 << ( nButton - 1 ) );
		break;
	case M_MOUSE_MOVED:
		{
			Point cDeltaMove;
			Point cAbsPos;

			if( pcEvent->FindPoint( "abs_pos", &cAbsPos ) == 0 )
			{
				/*
				 * An absolute pointer (vmmouse, tablet): "abs_pos" is the
				 * position on the screen in 0-65535 on each axis.  It goes
				 * straight to the screen, without mouse speed or
				 * acceleration; "delta_move" is filled in from the change
				 * for whoever reads it.
				 */
				Point cNewPos( floor( cAbsPos.x * ( g_pcScreenBitmap->m_nWidth - 1 ) / 65535.0 + 0.5 ),
					       floor( cAbsPos.y * ( g_pcScreenBitmap->m_nHeight - 1 ) / 65535.0 + 0.5 ) );

				pcEvent->RemoveName( "delta_move" );
				pcEvent->AddPoint( "delta_move", cNewPos - s_cMousePos );
				s_cMousePos = cNewPos;
			}
			else if( pcEvent->FindPoint( "delta_move", &cDeltaMove ) == 0 )
				s_cMousePos += cDeltaMove;
			else
			{
				dbprintf( "InputNode::EnqueueEvent() M_MOUSE_MOVED event missing delta_move entry\n" );
			}
			pcEvent->AddInt32( "_button", s_nMouseButtons );	// To be removed
			pcEvent->AddInt32( "_buttons", s_nMouseButtons );
			atomic_inc( &s_nMouseMoveEventCount );
			break;
		}
    }
	if( s_cMousePos.x < 0 )
		s_cMousePos.x = 0;
	if( s_cMousePos.x >= g_pcScreenBitmap->m_nWidth )
		s_cMousePos.x = g_pcScreenBitmap->m_nWidth - 1;
	if( s_cMousePos.y < 0 )
		s_cMousePos.y = 0;
	if( s_cMousePos.y >= g_pcScreenBitmap->m_nHeight )
		s_cMousePos.y = g_pcScreenBitmap->m_nHeight - 1;


	pcEvent->AddPoint( "_scr_pos", s_cMousePos );

	s_cEventQueue.AddMessage( pcEvent );
	s_cEventQueue.Unlock();


//  resume_thread( g_hEventThread );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void InputNode::EventLoop()
{
	for( ;; )
	{
		Message *pcEvent;
		int nKeyCode = 0;	/* "_raw_key" */

		for( ;; )
		{
			s_cEventQueue.Lock();
			pcEvent = s_cEventQueue.NextMessage();
			s_cEventQueue.Unlock();
			if( pcEvent != NULL && pcEvent->GetCode() == M_MOUSE_MOVED )
			{
				if( !atomic_dec_and_test( &s_nMouseMoveEventCount ) )
				{
					delete pcEvent;

					continue;
				}
				g_cLayerGate.Close();
				g_pcDispDrv->SetMousePos( static_cast < IPoint > ( s_cMousePos ) );
				g_cLayerGate.Open();
			} 
			break;
		}
		
		if( pcEvent != NULL )
		{
			const char *pzConvString;
			const char *pzRawString;

			if( ( pcEvent->GetCode() == M_KEY_DOWN || pcEvent->GetCode() == M_KEY_UP ) &&
				pcEvent->FindString( "_string", &pzConvString ) == 0 &&
				pcEvent->FindString( "_raw_string", &pzRawString ) == 0 )
			{
				/* From the input server: already translated, repeats included */
				int32 nQual = 0;
				bool bDeadKey = false;

				pcEvent->FindInt32( "_raw_key", &nKeyCode );
				pcEvent->FindInt32( "_qualifiers", &nQual );
				pcEvent->FindBool( "_deadkey", &bDeadKey );

				SetQualifierState( nQual );
				AppServer::GetInstance()->SendKeyCode( nKeyCode, nQual, pzConvString, pzRawString, bDeadKey );
			}
			else if( pcEvent->GetCode() == M_KEY_DOWN || pcEvent->GetCode() == M_KEY_UP )
			{
				dbprintf( "InputNode::EventLoop() key event without _string/_raw_string dropped\n" );
			} else {
				AppServer::GetInstance()->ResetEventTime(  );
				SrvWindow::HandleInputEvent( pcEvent );
			}
			delete pcEvent;
		}
		else
			snooze( 10000 );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

int32 InputNode::EventLoopEntry( void *pData )
{
	EventLoop();
	return ( 0 );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void InitInputSystem()
{
	/* Keyboard and mouse come from the input server (server.cpp passes its
	   events to EnqueueInputServerEvent()).  Without it there is no input:
	   init restarts it (restart = on-failure), and service and the serial
	   console still work. */
	g_hEventThread = spawn_thread( "input_thread", (void*)InputNode::EventLoopEntry, DISPLAY_PRIORITY, 0, NULL );
	resume_thread( g_hEventThread );
}
