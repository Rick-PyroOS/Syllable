/*
 *  The Syllable input server
 *	inputserverfilter.h - Copyright (C) 2008 Dee Sharpe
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

#ifndef __INPUT_SERVER_FILTER_H__
#define __INPUT_SERVER_FILTER_H__

#include <list>

#include <atheos/types.h>
#include <atheos/kernel.h>

#include <gui/region.h>
#include <gui/menu.h>
#include <gui/bitmap.h>

#include <storage/path.h>

#include <util/message.h>
#include <util/messagefilter.h>
#include <util/string.h>
#include <storage/path.h>
#include <gui/menu.h>
#include <gui/bitmap.h>

#include <servers/inputserver/protocol.h>

namespace os
{


class InputServerFilter
{
public:
	InputServerFilter( void );
	virtual ~InputServerFilter();
	
	/* Called on the pipeline thread, with the event queue locked, for every
	   event.  Key events already carry "_qualifiers", "_raw_key", "_string"
	   and "_raw_string" (the keymap is applied before the filters).
	   MF_DISCARD_MESSAGE drops the event; events put in tOutList replace it
	   (with MF_DISPATCH_MESSAGE).  A filter that drops a key-down also stops
	   that key's repeat. */
	virtual	MessageFilterResult	Filter( Message* pcMessage, MessageList& tOutList );
	/* A request to the input server that it doesn't handle itself (e.g.
	   IS_REGISTER_SHORTCUT) is offered to each loaded filter in turn, on the
	   input server's looper thread with the event queue locked, so it doesn't
	   run at the same time as Filter().  Fill pcReply and return 0 if it was
	   for this filter; -ENOSYS (the default) passes it on. */
	virtual status_t			HandleRequest( Message* pcRequest, Message* pcReply );
	virtual status_t			InitCheck( void );
	virtual status_t			Activate( bool bActivate );	
	
	status_t					GetScreenRegion( Region *cRegion ) const;
	
	virtual String				GetPath( void ) const;
	virtual status_t			SetPath( String& cPath );
		
	bool						operator!( void ) const;
	bool						operator==( const InputServerFilter& cFlt ) const;
	bool						operator!=( const InputServerFilter& cFlt ) const;

private:
	friend class InputServer;
	int32	GetLibHandle( void )				{		return( m_nLibHandle );		}
	void	SetLibHandle( int32 nLibHandle )	{		m_nLibHandle = nLibHandle;	}

protected:
	Menu	*m_pcMenu;
	Bitmap	*m_pcIcon;
	char	*m_zName;
	Path	*m_pcPath;
	int32	m_nLibHandle;
	
};

typedef InputServerFilter* instantiate_input_filter();

}
#endif /* __INPUT_SERVER_FILTER_H__ */

