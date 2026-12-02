#include <servers/libserver/protocol.h>

const char *init_state_name( int nState )
{
	switch( nState )
	{
		case INIT_STATE_STOPPED:	return "stopped";
		case INIT_STATE_WAITING:	return "waiting";
		case INIT_STATE_STARTING:	return "starting";
		case INIT_STATE_READY:		return "ready";
		case INIT_STATE_STOPPING:	return "stopping";
		case INIT_STATE_DONE:		return "done";
		case INIT_STATE_FAILED:		return "failed";
	}
	return "unknown";
}
