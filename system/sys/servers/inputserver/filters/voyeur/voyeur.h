

#ifndef _VOYEUR_H
#define _VOYEUR_H

#include <syllable/types.h>

#include <servers/inputserver/inputserverfilter.h>
#include <servers/inputserver/protocol.h>

#include "voyeurwindow.h"


class Voyeur : public InputServerFilter
{
public:
	Voyeur( void );
	~Voyeur();
	
	MessageFilterResult Filter( Message* pcMessage, MessageList& tOutList );
	status_t InitCheck( void );
	
private:
	VoyeurWindow*	m_pcWindow;
	bool			m_bSwallowedV;	// Ctrl+Alt+V's key-down was ours, so its key-up is too
};


#endif	// _VOYEUR_H

