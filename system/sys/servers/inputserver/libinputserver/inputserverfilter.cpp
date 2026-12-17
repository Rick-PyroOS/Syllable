#include <posix/errno.h>
#include <stdlib.h>
#include <syllable/types.h>
#include <syllable/inttypes.h>
#include <syllable/kdebug.h>

#include <gui/desktop.h>
#include <gui/region.h>

#include <util/message.h>
#include <util/messagefilter.h>

#include <servers/inputserver/inputserverfilter.h>
#include <servers/libserver/debug.h>	/* CALLED(): only with the debug switch on */


using namespace os;

InputServerFilter::InputServerFilter( void )
{
	CALLED();
	m_pcMenu = NULL;
	m_pcIcon = NULL;
	m_zName = NULL;
	m_pcPath = new Path();
	m_nLibHandle = -1;
}

InputServerFilter::~InputServerFilter()
{
	CALLED();

	if(m_pcPath)
		delete m_pcPath;

	free(m_zName);
}

// turn filter on/off
status_t InputServerFilter::Activate( bool bActivate )
{
	CALLED();

	return EOK;
}

MessageFilterResult InputServerFilter::Filter( Message* pcMessage, MessageList& tOutList )
{
	//CALLED();
	return MF_DISPATCH_MESSAGE;
}

status_t InputServerFilter::HandleRequest( Message* pcRequest, Message* pcReply )
{
	return -ENOSYS;
}

status_t InputServerFilter::InitCheck( void )
{
	CALLED();
	return EOK;
}

status_t InputServerFilter::GetScreenRegion( Region *pcRegion ) const
{
	//CALLED();

	Desktop cScreen;
	
	IRect cRect(IPoint(0, 0), cScreen.GetResolution());
	
	pcRegion->Set(cRect);
	
	return EOK;
}


String InputServerFilter::GetPath( void ) const
{
	//CALLED();

	return( m_pcPath->GetPath() );
}

status_t InputServerFilter::SetPath( os::String& cPath )
{
	//CALLED();

	m_pcPath->SetTo(cPath);
	return EOK;
}

bool InputServerFilter::operator!( void ) const
{
	//CALLED();
	return (this == NULL);
}

bool InputServerFilter::operator==( const InputServerFilter& cFlt ) const
{
	//CALLED();
	return (this == &cFlt);
}

bool InputServerFilter::operator!=( const InputServerFilter& cFlt ) const
{
	//CALLED();
	return (this != &cFlt);
}

