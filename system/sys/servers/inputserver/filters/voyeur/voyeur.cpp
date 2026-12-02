


#include <syllable/types.h>
#include <syllable/kernel.h>
#include <util/string.h>

#include <posix/errno.h>
#include <stdio.h>

#include <gui/guidefines.h>

#include <servers/inputserver/protocol.h>

#include "voyeur.h"
#include "voyeurwindow.h"
#include <servers/libserver/debug.h>	/* CALLED(): only with the debug switch on */


//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Voyeur::Voyeur( void )
	: m_bLCtrl( false ), m_bRCtrl( false ), m_bLAlt( false ), m_bRAlt( false )
{
	CALLED();
	
	m_pcWindow = new VoyeurWindow(Rect(100, 125, 700, 500));
	m_pcWindow->Show();
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Voyeur::~Voyeur()
{
	CALLED();
	
	/* A window is a looper: it is terminated, not deleted (it deletes
	   itself).  Not locked first: Terminate() waits for the window thread
	   to end, and that thread can't while we hold its lock (the input
	   server hung here on every quit and restart). */
	if(m_pcWindow)
		m_pcWindow->Terminate();
	m_pcWindow = NULL;
}

//----------------------------------------------------------------------------
// Key event decoding
//
// _raw_key is the Syllable raw key code the device sent: bits 0-6 are the key
// number (see the table in server/keyboard.cpp) and bit 7 (0x80) is set on
// release, so Left Win is 0x66 down / 0xe6 up.
//----------------------------------------------------------------------------

static const char* RawKeyName( int nKey )
{
	static const char* const apzNames[] = {
		/* 0x00 */ "none", "Esc", "F1", "F2", "F3", "F4", "F5", "F6",
		/* 0x08 */ "F7", "F8", "F9", "F10", "F11", "F12", "PrintScreen", "ScrollLock",
		/* 0x10 */ "Pause", "`", "1", "2", "3", "4", "5", "6",
		/* 0x18 */ "7", "8", "9", "0", "-", "=", "Backspace", "Insert",
		/* 0x20 */ "Home", "PageUp", "NumLock", "KP /", "KP *", "KP -", "Tab", "Q",
		/* 0x28 */ "W", "E", "R", "T", "Y", "U", "I", "O",
		/* 0x30 */ "P", "[", "]", "\\", "Delete", "End", "PageDown", "KP 7",
		/* 0x38 */ "KP 8", "KP 9", "KP +", "CapsLock", "A", "S", "D", "F",
		/* 0x40 */ "G", "H", "J", "K", "L", ";", "'", "Enter",
		/* 0x48 */ "KP 4", "KP 5", "KP 6", "LShift", "Z", "X", "C", "V",
		/* 0x50 */ "B", "N", "M", ",", ".", "/", "RShift", "Up",
		/* 0x58 */ "KP 1", "KP 2", "KP 3", "KP Enter", "LCtrl", "LAlt", "Space", "RAlt",
		/* 0x60 */ "RCtrl", "Left", "Down", "Right", "KP 0", "KP .", "LWin", "RWin",
		/* 0x68 */ "Menu",
	};

	if( nKey >= 0 && nKey < (int)( sizeof( apzNames ) / sizeof( apzNames[0] ) ) )
		return apzNames[nKey];
	if( nKey == 0x7e )
		return "SysRq";
	if( nKey == 0x7f )
		return "Break";
	return "?";
}

static void QualifierNames( uint32 nQual, char* pzDst, size_t nSize )
{
	static const struct { uint32 nMask; const char* pzName; } asQuals[] = {
		{ QUAL_LSHIFT, "LSHIFT" }, { QUAL_RSHIFT, "RSHIFT" },
		{ QUAL_LCTRL, "LCTRL" }, { QUAL_RCTRL, "RCTRL" },
		{ QUAL_LALT, "LALT" }, { QUAL_RALT, "RALT" },
		{ QUAL_LSUPER, "LSUPER" }, { QUAL_RSUPER, "RSUPER" },
		{ QUAL_MENU, "MENU" },
		{ QUAL_REPEAT, "REPEAT" }, { QUAL_DEADKEY, "DEADKEY" },
	};
	uint32 nKnown = 0;
	size_t nLen = 0;

	pzDst[0] = '\0';
	for( size_t i = 0; i < sizeof( asQuals ) / sizeof( asQuals[0] ); i++ )
	{
		nKnown |= asQuals[i].nMask;
		if( nQual & asQuals[i].nMask )
			nLen += snprintf( pzDst + nLen, nLen < nSize ? nSize - nLen : 0, "%s%s", nLen ? "|" : "", asQuals[i].pzName );
	}
	if( nQual & ~nKnown )
		nLen += snprintf( pzDst + nLen, nLen < nSize ? nSize - nLen : 0, "%s0x%x", nLen ? "|" : "", (unsigned)( nQual & ~nKnown ) );
	if( nLen == 0 )
		snprintf( pzDst, nSize, "none" );
}

/* Printable form of a key string plus its bytes in hex: "a" (61), "\n" is (0a) */
static void DescribeString( const char* pzString, char* pzDst, size_t nSize )
{
	size_t nLen = 0;
	bool bPrintable = pzString[0] != '\0';

	for( const unsigned char* p = (const unsigned char*)pzString; *p; p++ )
		if( *p < 0x20 || *p == 0x7f )
			bPrintable = false;

	nLen += snprintf( pzDst, nSize, bPrintable ? "\"%s\" (" : "(", pzString );
	for( const unsigned char* p = (const unsigned char*)pzString; *p && nLen < nSize; p++ )
		nLen += snprintf( pzDst + nLen, nSize - nLen, "%s%02x", p == (const unsigned char*)pzString ? "" : " ", *p );
	if( nLen < nSize )
		snprintf( pzDst + nLen, nSize - nLen, pzString[0] ? ")" : "empty)" );
}

static void InsertKeyEvent( VoyeurWindow* pcWindow, Message* pcMessage )
{
	int32 nKey = 0;
	int32 nRaw = 0;
	int32 nQual = 0;
	const char* pzString = "";
	const char* pzRawString = "";
	char zQual[128];
	char zString[96];
	char zRawString[96];
	char zBuffer[256];

	pcMessage->FindInt32( "_key", &nKey );
	if( pcMessage->FindInt32( "_raw_key", &nRaw ) != 0 )
		nRaw = nKey;
	pcMessage->FindInt32( "_qualifiers", &nQual );
	pcMessage->FindString( "_string", &pzString );
	pcMessage->FindString( "_raw_string", &pzRawString );

	QualifierNames( nQual, zQual, sizeof( zQual ) );
	DescribeString( pzString, zString, sizeof( zString ) );
	DescribeString( pzRawString, zRawString, sizeof( zRawString ) );

	snprintf( zBuffer, sizeof( zBuffer ), "%s  key 0x%02x %-11s raw 0x%02x  qual 0x%03x %s\n",
		( pcMessage->GetCode() == M_KEY_UP ) ? "KEY_UP  " : "KEY_DOWN",
		(unsigned)( nRaw & 0x7f ), RawKeyName( nRaw & 0x7f ), (unsigned)nRaw,
		(unsigned)nQual, zQual );
	pcWindow->Append( zBuffer );
	snprintf( zBuffer, sizeof( zBuffer ), "          string %s  raw string %s\n\n", zString, zRawString );
	pcWindow->Append( zBuffer );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

MessageFilterResult Voyeur::Filter( Message* pcMessage, MessageList tOutList )
{
	//CALLED();
	
	/* Ctrl+Alt+V shows or hides the window (it hides when closed).  Filters
	   run before the key events get their qualifiers, so the Ctrl and Alt
	   keys are followed here from the raw codes (bit 7: released). */
	if(pcMessage->GetCode() == M_KEY_DOWN || pcMessage->GetCode() == M_KEY_UP) {
		int32 nRaw = 0;
		if(pcMessage->FindInt32("_raw_key", &nRaw) != 0)
			pcMessage->FindInt32("_key", &nRaw);
		bool bDown = pcMessage->GetCode() == M_KEY_DOWN && !(nRaw & 0x80);
		switch(nRaw & 0x7f) {
			case 0x5c: m_bLCtrl = bDown; break;		// LCtrl
			case 0x60: m_bRCtrl = bDown; break;		// RCtrl
			case 0x5d: m_bLAlt = bDown; break;		// LAlt
			case 0x5f: m_bRAlt = bDown; break;		// RAlt
			case 0x4f:								// V
				if((m_bLCtrl || m_bRCtrl) && (m_bLAlt || m_bRAlt)) {
					if(bDown)
						m_pcWindow->Toggle();
					return MF_DISCARD_MESSAGE;
				}
				break;
		}
	}
	if(!m_pcWindow->IsShown())
		return MF_DISPATCH_MESSAGE;
	
	switch(pcMessage->GetCode()) {
		case M_MOUSE_DOWN: {
			int32 nButton;
			char zBuffer[256];
						
			pcMessage->FindInt32("_button", &nButton);
			
			m_pcWindow->Append("****** Voyeur ****** : M_MOUSE_DOWN\n");
			snprintf(zBuffer, sizeof(zBuffer), "****** Voyeur ****** : Buttons pressed:  %d\n", nButton);
			m_pcWindow->Append(zBuffer);
			m_pcWindow->Append("\n");
		} break;
		case M_MOUSE_UP: {
			int32 nButton;
			char zBuffer[256];
						
			pcMessage->FindInt32("_button", &nButton);
			
			m_pcWindow->Append("****** Voyeur ****** : M_MOUSE_UP\n");
			snprintf(zBuffer, sizeof(zBuffer), "****** Voyeur ****** : Buttons pressed:  %d\n", nButton);
			m_pcWindow->Append(zBuffer);
			m_pcWindow->Append("\n");
		} break;
		case M_MOUSE_MOVED: {
			Point cDeltaMove;
			char zBuffer[256];
						
			pcMessage->FindPoint("delta_move", &cDeltaMove);
			
			m_pcWindow->Append("****** Voyeur ****** : M_MOUSE_MOVED\n");
			snprintf(zBuffer, sizeof(zBuffer), "****** Voyeur ****** : X:  %f, Y:  %f\n", cDeltaMove.x, cDeltaMove.y);
			m_pcWindow->Append(zBuffer);
			m_pcWindow->Append("\n");
		} break;
		case M_WHEEL_MOVED: {
			Point cDeltaMove;
			char zBuffer[256];
						
			pcMessage->FindPoint("delta_move", &cDeltaMove);
			
			m_pcWindow->Append("****** Voyeur ****** : M_WHEEL_MOVED\n");
			snprintf(zBuffer, sizeof(zBuffer), "****** Voyeur ****** : X:  %f, Y:  %f\n", cDeltaMove.x, cDeltaMove.y);
			m_pcWindow->Append(zBuffer);
			m_pcWindow->Append("\n");
		} break;
		case M_KEY_DOWN:
		case M_KEY_UP:
			InsertKeyEvent( m_pcWindow, pcMessage );
			break;
	}
	
	return MF_DISPATCH_MESSAGE;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

status_t Voyeur::InitCheck( void )
{
	CALLED();
	
	return EOK;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

extern "C" InputServerFilter* init_isf_addon()
{
	CALLED();
		
	// this is where it all starts
	// make sure this function is exported!
	
    try {
		InputServerFilter* pcISF = new Voyeur();
		return( pcISF );
    } catch( std::exception&  cExc ) {
		return( NULL );
    }
}

