#include <stdlib.h>
#include <string.h>

#include <posix/errno.h>
#include <gui/bitmap.h>
#include <gui/menu.h>

#include <servers/inputserver/inputservermethod.h>
#include <servers/inputserver/inputserverhost.h>
#include <servers/libserver/debug.h>	/* CALLED(): only with the debug switch on */

using namespace os;



InputServerMethod::InputServerMethod( const char *zName, Bitmap *pcIcon )
{
	CALLED();
	
	// The base constructor set the members to NULL and made m_pcPath
	SetName(zName);
	SetIcon(pcIcon);
}

InputServerMethod::~InputServerMethod()
{
	CALLED();
	
	// m_zName and m_pcPath are freed by ~InputServerFilter()
	delete m_pcIcon;
	m_pcIcon = NULL;

	delete m_pcMenu;
	m_pcMenu = NULL;
}

// turn method on/off
status_t InputServerMethod::Activate( bool bActivate )
{
	CALLED();
	
	return EOK;
}

status_t InputServerMethod::EnqueueMessage( Message *pcMessage )
{
	//CALLED();
	
	InputServerHost *pcHost = InputServerHost::GetHost();
	return pcHost ? pcHost->EnqueueMethodMessage(pcMessage) : -ENOSYS;
}

status_t InputServerMethod::SetName( const char *zName )
{
	CALLED();
	
	free(m_zName);
	m_zName = (zName != NULL) ? strdup(zName) : NULL;

	return EOK;
}

os::String InputServerMethod::GetName() const 
{
	return os::String(m_zName != NULL ? m_zName : "");
}

status_t InputServerMethod::SetIcon( Bitmap *pcIcon )
{
	CALLED();
	
	if(m_pcIcon != pcIcon)
		delete m_pcIcon;
	
	m_pcIcon = pcIcon;
	return EOK;
}

os::Bitmap* InputServerMethod::GetIcon(){
	return m_pcIcon;
}


status_t InputServerMethod::SetMenu( Menu *pcMenu, Messenger *pcTarget )
{
	CALLED();
	
	if(m_pcMenu != pcMenu)
		delete m_pcMenu;
	
	m_pcMenu = pcMenu;
	if(m_pcMenu != NULL && pcTarget != NULL)
		m_pcMenu->SetTargetForItems(*pcTarget);
	return EOK;
}

os::Menu* InputServerMethod::GetMenu()
{
	return m_pcMenu;
}

String InputServerMethod::GetPath( void ) const
{
	//CALLED();
	return( m_pcPath->GetPath() );
}

status_t InputServerMethod::SetPath( String& cPath )
{
	//CALLED();
	m_pcPath->SetTo(cPath);
	return EOK;
}

bool InputServerMethod::operator!( void ) const
{
	//CALLED();
	return (this == NULL);
}

bool InputServerMethod::operator==( const InputServerMethod& cMeth ) const
{
	//CALLED();
	return (this == &cMeth);
}

bool InputServerMethod::operator!=( const InputServerMethod& cMeth ) const
{
	//CALLED();
	return (this != &cMeth);
}

