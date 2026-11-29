#include <servers/inputserver/inputserverhost.h>

using namespace os;

static InputServerHost* s_pcHost = NULL;

InputServerHost* InputServerHost::GetHost( void )
{
	return s_pcHost;
}

void InputServerHost::SetHost( InputServerHost* pcHost )
{
	s_pcHost = pcHost;
}
