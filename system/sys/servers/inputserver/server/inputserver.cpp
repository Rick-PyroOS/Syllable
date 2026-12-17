#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/debug.h>
#include <sys/stat.h>
#include <unistd.h>
#include <signal.h>
#include <stdexcept>
#include <math.h>
#include <string.h>
#include <appserver/keymap.h>
#include <appserver/protocol.h>
#include <atheos/msgport.h>
#include <atheos/kernel.h>
#include <atheos/time.h>
#include <atheos/semaphore.h>
#include <atheos/threads.h>
#include <atheos/types.h>
#include <atheos/image.h>
#include <util/settings.h>

#include <gui/guidefines.h>

#include <storage/nodemonitor.h>

#include <util/locker.h>
#include <util/string.h>
#include <servers/libserver/server.h>


#include <servers/inputserver/protocol.h>
#include <servers/inputserver/inputsettings.h>
#include "inputserver.h"
#include "inputserverpaths.h"
#include "posix/fcntl.h"
#include "settings.h"
#include "inputnode.h"
#include "offlinewindow.h"
#include "servers/inputserver/keyboard.h"
#include <storage/directory.h>
#include <storage/path.h>
#include <util/application.h>
#include <util/message.h>
#include <servers/libserver/debug.h>	/* CALLED(): only with the debug switch on */

using namespace os;

InputServer* g_pcInServ;

bool InputServer::s_bRestart = false;
bool InputServer::s_bQuit = false;
bool InputServer::s_bInputMethodAware = false;
volatile uint32 InputServer::s_nPipelineBeat = 0;

/* The pipeline watchdog.  Pipe() wakes at least every 0.5 s and counts each
   pass; the main thread checks every 2 s that the thread is still there and
   the count still moves.  If the pipeline thread died (a filter crashed it:
   a signal ends only the thread it hit) or is stuck, no event reaches the
   appserver while the process looks alive, so the input server exits with
   status 1 and init restarts it (restart = on-failure). */
enum { PIPELINE_WATCHDOG_TIMER = 0x77646f67 };
static const bigtime_t PIPELINE_CHECK_INTERVAL = 2000000;
static const bigtime_t PIPELINE_STUCK_AFTER = 10000000;

os::Settings *InputServer::s_pcSettings = NULL;
keymap* InputServer::s_psKeymap = NULL;
String* InputServer::s_pcKeymapPath = NULL;
InputServerSettings InputServer::s_cInputSettings;



MessageQueue InputServer::s_cEventQueue;
MessageQueue InputServer::s_cMethodEventQueue;

/* Counts the events queued for the pipeline: the enqueue functions release
 * it and Pipe() sleeps on it, so the pipeline thread only runs when there is
 * something to do (it used to spin on the queue lock and hold a CPU). */
static sem_id s_hEventSem = -1;


InputServer::InputServer()
	: Application( "input_server", os::Application::APP_SERVER )
{
	CALLED();
	
	// Initialize port to useless value
	m_hAppServerPort = -1;
	m_hPipeline = -1;
	m_nLastBeat = 0;
	m_nLastBeatChange = 0;
	m_pcActiveMethod = NULL;
	m_pcOfflineWindow = NULL;
	
	// ****** Make sure that the maps, queue & sets are empty
	
	// Device set
	if(!m_tDevices.IsEmpty())
		m_tDevices.MakeEmpty();
	
	// Method set
	if(!m_tMethods.IsEmpty())
		m_tMethods.MakeEmpty();
	
	// Filter set
	if(!m_tFilters.IsEmpty())
		m_tFilters.MakeEmpty();
	
	// Monitored input map
	if(!m_tDevNodes.IsEmpty())
		m_tDevNodes.MakeEmpty();
	
	// Monitored addons map
	if(!m_tAddonNodes.IsEmpty())
		m_tAddonNodes.MakeEmpty();

	// libinputserver's add-on classes reach us through this
	InputServerHost::SetHost( this );
}

InputServer::~InputServer()
{
	CALLED();

	SaveConfig();
	UnloadAllDevices();
	UnloadAllMethods();
	UnloadAllFilters();

	if( InputServerHost::GetHost() == this )
		InputServerHost::SetHost( NULL );
}

bool InputServer::OkToQuit()
{
	CALLED();
	/* Only M_SERVER_QUIT or M_SERVER_RESTART end the server */
	return s_bQuit || s_bRestart;
}


thread_id InputServer::Start( void )
{
	CALLED();
	
	// setup our port & get port for appserver
	m_hInputServerPort = GetMsgPort();

	// Before the devices load, so their first events wake the pipeline
	if( s_hEventSem < 0 )
		s_hEventSem = create_semaphore( "inputserver_events", 0, 0 );

#ifdef __INPUTSERVER_TEST_APP__
	while(m_hAppServerPort < 0) {
		//dbprintf( "%s: Test mode, looking for 'is_test_app' port\n", __PRETTY_FUNCTION__ );
		m_hAppServerPort = find_port("l:is_test_app");
		if( m_hAppServerPort < 0 )
			snooze( 100000 );
	}
#else
	// The input server is started at boot alongside the appserver; wait for it
	while(m_hAppServerPort < 0) {
		m_hAppServerPort = get_app_server_port();
		if( m_hAppServerPort < 0 )
			snooze( 100000 );
	}
#endif
	
	make_port_public(m_hInputServerPort);
	//dbprintf("%s: Inputserver running at port %i\n", __PRETTY_FUNCTION__, m_hInputServerPort);
	
	// setup messenger
	m_pcMessenger = new Messenger(m_hAppServerPort);
	
	// Start monitoring addons
	StartMonitoringAddon("methods");
	StartMonitoringAddon("filters");
	StartMonitoringAddon("devices");
	
	// Load configuration file, devices, filters & methods
	LoadConfig();
	LoadAllFilters();
	LoadAllMethods();
	LoadAllDevices();
	SendSettingsToAppserver();

	// Start Pipe thread here
	m_hPipeline = spawn_thread( "__pipeline__", (void*)InputServer::Pipeline, URGENT_DISPLAY_PRIORITY, 0, this );
	
	resume_thread(m_hPipeline);
	m_nLastBeat = s_nPipelineBeat;
	m_nLastBeatChange = get_system_time();
	AddTimer( this, PIPELINE_WATCHDOG_TIMER, PIPELINE_CHECK_INTERVAL, false );

	// Key repeat thread
	m_hKeyRepeat = spawn_thread( "__key_repeat__", ( void * )InputServer::KeyRepeat, URGENT_DISPLAY_PRIORITY, 0, this );
	resume_thread( m_hKeyRepeat );

	// Tell init_server we're up (does nothing when it didn't start us)
	os::server_notify_ready( NULL, m_hInputServerPort );

	return Application::Run();
}

status_t InputServer::SendSettingsToAppserver()
{
	os::Message *pcMessage = new os::Message( DR_SET_INPUTSERVER_SETTINGS );
	pcMessage->AddObject( INPUTSERVER_SETTINGS_NAME, s_cInputSettings );
	if( s_pcKeymapPath != NULL )
		pcMessage->AddString( INPUTSERVER_KEYMAP_NAME, *s_pcKeymapPath );
	status_t nStatus = m_pcMessenger->SendMessage( pcMessage );
	return nStatus;
}

void InputServer::HandleMessage( Message* pcMessage )
{
	CALLED();
	
	if(!pcMessage) {
		//dbprintf("%s: Inputserver does not understand this NULL message!\n", __PRETTY_FUNCTION__);
		return;
	}
	
	// server messages
	if(HandleServerMessage(pcMessage) >=0 )
		return;
	
	// nodemonitor generated messages
	if(HandleNodeMessage(pcMessage) >=0 )
		return;
	
	// inputserver (only) messages
	if(HandleISMessage(pcMessage) >=0 )
		return;
	
	// device (only) messages
	if(HandleDeviceMessage(pcMessage) >=0 )
		return;
	
	// requests for a filter (global shortcuts)
	if(HandleFilterRequest(pcMessage) >=0 )
		return;
	
	Application::HandleMessage(pcMessage);	
}

status_t InputServer::EnqueueDeviceMessage( Message* pcMessage )
{
	//CALLED();
	
	s_cEventQueue.Lock();
	s_cEventQueue.AddMessage(pcMessage);
	s_cEventQueue.Unlock();
	if( s_hEventSem >= 0 )
		unlock_semaphore( s_hEventSem );
	
	return EOK;
}

status_t InputServer::EnqueueMethodMessage( Message* pcMessage )
{
	//CALLED();
	
	s_cMethodEventQueue.Lock();
	s_cMethodEventQueue.AddMessage(pcMessage);
	s_cMethodEventQueue.Unlock();
	if( s_hEventSem >= 0 )
		unlock_semaphore( s_hEventSem );
	
	return EOK;
}

status_t InputServer::RegisterDevices( InputServerDevice* pcDevice )
{
	CALLED();
	
	bool bFound = false;
	
	if(!pcDevice)
		return -ENODEV;
	
	// Check to see if device is already registered
	if(m_tDevices.HasObj(pcDevice)) {
		//dbprintf("%s: Input device is already registered\n", __PRETTY_FUNCTION__);
		bFound = true;
	}
	
	// If device is not found, then add it to device set
	if(!bFound) {
		//dbprintf("%s: Registering input device\n", __PRETTY_FUNCTION__);
		m_tDevices.Insert(pcDevice);
	}
		
	return EOK;
}

status_t InputServer::UnregisterDevices( InputServerDevice* pcDevice )
{
	CALLED();
	
	bool bFound = true;
	
	if(!pcDevice)
		return -ENODEV;
	
	// Check to see if device is registered
	if(!m_tDevices.HasObj(pcDevice)) {
		//dbprintf("%s: Input device is not registered\n", __PRETTY_FUNCTION__);		
		bFound = false;
	}
	
	// If device is not found, then add it to device set
	if(bFound) {
		//dbprintf("%s: Unregistering Input device\n", __PRETTY_FUNCTION__);
		m_tDevices.Remove(pcDevice);
	}
		
	return EOK;
}

status_t InputServer::StartStopDevices( const char *zName, InputDeviceType_t eType, bool bStart )
{
	CALLED();
	
	InputServerDevice *pcISD = m_tDevices.GetFirstObj();
	
	while(pcISD != m_tDevices.End()) {
		if(pcISD->HasDevice(zName, eType)) {
			if(bStart)
				pcISD->Start(zName);
			else {
				pcISD->Stop(zName);
				return EOK;
			}
		}
		pcISD = m_tDevices.GetNextObj(pcISD);
	}
	
	return -ENODEV;
}

status_t InputServer::StartStopDevices( InputServerDevice& cDevice, bool bStart )
{
	CALLED();
	
	if(&cDevice != NULL) {
		if(bStart)
			cDevice.StartAll();
		else {
			cDevice.StopAll();
			return EOK;
		}
	}
	
	return -ENODEV;	
}

status_t InputServer::ControlDevices( const char *zName, InputDeviceType_t eType, uint32 nCode, Message* pcMessage, void *pCookie )
{
	CALLED();
	
	InputServerDevice *pcISD = m_tDevices.GetFirstObj();
	
	while(pcISD != m_tDevices.End()) {
		if(pcISD->HasDevice(zName, eType)) {
			pcISD->Control(zName, nCode, pcMessage, pCookie);
			return EOK;
		}
		pcISD = m_tDevices.GetNextObj(pcISD);
	}
	
	return -ENODEV;
}

status_t InputServer::StartMonitoringDevice( const char *zDevDir, InputDeviceRef *pcDevice )
{
	CALLED();
	
	NodeMonitor *pcMonitor;

	String cPath = INPUT_DEVICE_DIR;

	//dbprintf( "StartMonitoringDevice Path: %s\n", cPath.c_str() );
	// //dbprintf( "StartMonitoringDevice: Exists:  %d\n", os::Directory::Exists( cPath ) );


	// Build path
	if((cPath += zDevDir) == NULL) {
		//dbprintf("%s: String::operator+=() error\n", __PRETTY_FUNCTION__);
		return -ENOMEM;
	}
	
	// Is it already being monitored?
	InputNode *pcNode = m_tDevNodes.GetFirstObj();
	
	while(pcNode != m_tDevNodes.End()) {
		if(pcNode->GetPath() == cPath)
			return -EALREADY;
		
		pcNode = m_tDevNodes.GetNextObj(pcNode);
	}
	
	// Create inputnode
	InputNode *pcInputNode = new InputNode(cPath, NWATCH_ALL | NWATCH_FULL_DST_PATH, this, pcDevice);
	
	// Add to monitored list
	m_tDevNodes.Insert(pcInputNode);
	
	return EOK;
}

status_t InputServer::StopMonitoringDevice( const char *zDevDir, InputDeviceRef *pcDevice )
{
	CALLED();
	
	NodeMonitor *pcMonitor;
	String cPath = INPUT_DEVICE_DIR;

	// Build path
	if((cPath += zDevDir) == NULL) {
		//dbprintf("%s: String::operator+=() error\n", __PRETTY_FUNCTION__);
		return -ENOMEM;
	}
	
	// Is it already being monitored?
	InputNode *pcNode = m_tDevNodes.GetFirstObj();
	
	while(pcNode != m_tDevNodes.End()) {
		if(pcNode->GetPath() == cPath)
			break;
		
		pcNode = m_tDevNodes.GetNextObj(pcNode);
	}
	
	if(pcNode == m_tDevNodes.End())
		return -EINVAL;
	
	// Remove from monitored list
	m_tDevNodes.Remove(pcNode);
	
	// Stop monitoring
	delete pcNode;
	
	return EOK;
}

status_t InputServer::StartMonitoringAddon( const char *zDevDir )
{
	CALLED();
	NodeMonitor *pcMonitor;
	InputNode *pcNode;

	String cPath = os::String().Format("%s%s",INPUTSERVER_ADDON_DIR,zDevDir);
	
	//dbprintf( "StartMonitoringAddon: %s\n", cPath.c_str() );

	// A missing add-on folder (no methods installed, say) is not an error:
	// skip it rather than let os::Directory throw and abort the server.
	if( !os::Directory::Exists( cPath ) ) {
		//dbprintf( "StartMonitoringAddon: %s does not exist, not monitored\n", cPath.c_str() );
		return -ENOENT;
	}


	
	// Is it already being monitored?
	if(!m_tAddonNodes.IsEmpty()) {
		pcNode = m_tAddonNodes.GetFirstObj();
		
		while(pcNode != m_tAddonNodes.End()) {
			if(pcNode->GetPath() == cPath)
				return -EALREADY;
			
			pcNode = m_tAddonNodes.GetNextObj(pcNode);
		}
	}
	
	// Create inputnode
	InputNode *pcInputNode;
	try {
		pcInputNode = new InputNode(cPath, NWATCH_DIR | NWATCH_FULL_DST_PATH, this);
	} catch( std::exception &e ) {
		//dbprintf( "StartMonitoringAddon: cannot monitor %s: %s\n", cPath.c_str(), e.what() );
		return -EIO;
	} catch( ... ) {
		//dbprintf( "StartMonitoringAddon: cannot monitor %s\n", cPath.c_str() );
		return -EIO;
	}
	
	// Add to monitored list
	m_tAddonNodes.Insert(pcInputNode);
	
	return EOK;
}

status_t InputServer::StopMonitoringAddon( const char *zDevDir )
{
	CALLED();
	
	NodeMonitor *pcMonitor;
	InputNode *pcNode;
	String cPath = INPUTSERVER_ADDON_DIR;

	// Build path
	cPath += zDevDir;
	
	// Is it already being monitored?
	if(!m_tAddonNodes.IsEmpty()) {
		pcNode = m_tAddonNodes.GetFirstObj();
		
		while(pcNode != m_tAddonNodes.End()) {
			if(pcNode->GetPath() == cPath)
				return -EALREADY;
			
			pcNode = m_tAddonNodes.GetNextObj(pcNode);
		}
	}
	
	if(pcNode == m_tAddonNodes.End())
		return -EINVAL;
	
	// Remove from monitored list
	m_tAddonNodes.Remove(pcNode);
	
	// Stop monitoring
	delete pcNode;
	
	return EOK;
}

status_t InputServer::KeyRepeat( void *pData )
{
	CALLED();

	InputServer *pcThis = ( InputServer * )pData;

	// Repeats are already translated, so they skip PrepareEvent()
	while( !s_bRestart && !s_bQuit )
	{
		Message *pcEvent = PollKeyRepeat();
		if( pcEvent != NULL )
		{
			pcEvent->AddInt64( INPUTSERVER_EVENT_TIMESTAMP, get_system_time() );
			pcThis->m_pcMessenger->SendMessage( pcEvent );
			delete pcEvent;
		}
		snooze( 10000 );
	}

	return EOK;
}

status_t InputServer::Pipeline( void *pData )
{
	CALLED();
	
	InputServer *pcThis = (InputServer*)pData;
	
	pcThis->Pipe();
	
	return EOK;
}

void InputServer::Pipe( void )
{
	CALLED();
	
	while(!s_bRestart && !s_bQuit) {
		s_nPipelineBeat++;		// the watchdog's sign of life
		/* Sleep until an event is queued.  The timeout only lets the loop
		 * notice s_bRestart / s_bQuit; one pass drains the whole queue, so
		 * the passes left over in the count just find it empty. */
		if( s_hEventSem < 0 )
			snooze( 10000 );	// no semaphore: fall back to polling, gently
		else if( lock_semaphore_x( s_hEventSem, 1, 0, 500000 ) < 0 )
			continue;

		if(s_cEventQueue.Lock()) {
			if(!s_cEventQueue.IsEmpty() || !s_cMethodEventQueue.IsEmpty()) {
				CleanupEvents(&s_cEventQueue);
				MethodizeEvents(&s_cEventQueue);
				TranslateEvents(&s_cEventQueue);	// before the filters: they see the qualifiers
				FilterEvents(&s_cEventQueue);
				DispatchEvents(&s_cEventQueue);
			}
			
			s_cEventQueue.Unlock();
		}
	}
	
	//dbprintf("%s: Message pipeline terminating....Is something wrong?\n", __PRETTY_FUNCTION__);
}

bool InputServer::CleanupEvents( MessageQueue* pcEvents )
{
	//CALLED();
	
	return true;
}

bool InputServer::MethodizeEvents( MessageQueue* pcEvents )
{
	//CALLED();
	
	Message* pcMsg;
	Message cTranslated;
	MessageList tNewEvents;
	int32 nCount;
	int32 nIndex;
	int32 nOpCode;
	bool bRemoveEvent;
	bool bInlineOnly;
	bool bConfirmed;
	
	if(!m_pcActiveMethod)
		return true;
	
	nCount = pcEvents->GetMessageCount();
	
	for(nIndex = 0; nIndex < nCount;) {
		FilterEvent(m_pcActiveMethod, pcEvents, nIndex, nCount);
	}
	
	s_cMethodEventQueue.Lock();
	
	// Move method events into main event queue - they aren't methodized.
	// NextMessage() unlinks without deleting, so the message just moves.
	while((pcMsg = s_cMethodEventQueue.NextMessage()) != NULL)
		pcEvents->AddMessage(pcMsg);
	
	s_cMethodEventQueue.Unlock();
	
	if(!s_bInputMethodAware) {
		// Handle non-inputmethod aware views
		nCount = pcEvents->GetMessageCount();
		
		// Possibly add new events that don't need to be rechecked
		for(nIndex = 0; nIndex < nCount; nIndex++) {
			pcMsg = pcEvents->FindMessage(nIndex);
			if(pcMsg->GetCode() != M_INPUT_METHOD_EVENT)
				continue;
			
			//dbprintf("%s: Input method event received\n", __PRETTY_FUNCTION__);
			
			bRemoveEvent = true;
			
			if(pcMsg->FindInt32("os:opcode", &nOpCode) == EOK) {
				if(pcMsg->FindBool("os:inline_only", &bInlineOnly) != EOK)
					bInlineOnly = false;
				
				if(bInlineOnly) {
					if(nOpCode == INPUT_METHOD_CHANGED && pcMsg->FindBool("os:confirmed", &bConfirmed) == EOK &&
					   bConfirmed && pcMsg->FindMessage("os:translated", &cTranslated) == EOK) {
					
						// Translate for non-aware view
						*pcMsg = cTranslated;
						bRemoveEvent = false;
					}
				} else {
					if(!m_pcOfflineWindow && nOpCode == INPUT_METHOD_STARTED)
						m_pcOfflineWindow = new OfflineWindow();
					
					if(m_pcOfflineWindow) {
						m_pcOfflineWindow->HandleInputEventMessage(pcMsg, tNewEvents);
						
						if(!tNewEvents.empty()) {
							while(!tNewEvents.empty()) {
								// The queue owns (and later deletes) what it holds
								pcEvents->AddMessage(new Message(tNewEvents.front()));
								tNewEvents.pop_front();
							}
							
							nOpCode = INPUT_METHOD_STOPPED;
						}
						
						if(nOpCode == INPUT_METHOD_STOPPED) {
							m_pcOfflineWindow->PostMessage(M_QUIT_REQUESTED);
							m_pcOfflineWindow = NULL;
						}
					}
				}
			}
			
			if(bRemoveEvent) {
				// Offline window ate the event
				pcEvents->RemoveMessage(pcMsg);
				nIndex--;
				nCount--;
			}
		}
	}
	
	return (pcEvents->GetMessageCount() > 0);
}

/* Apply the keymap and qualifiers to the key events (TranslateKeyEvent()),
 * so the filters see "_qualifiers", "_raw_key" and "_string".  Each key event
 * is translated once: INPUTSERVER_EVENT_TRANSLATED marks it, and
 * PrepareEvent() translates only what is not marked (events a filter adds).
 * Runs after MethodizeEvents(), so input methods still see raw keys, as they
 * did when translation was done at dispatch. */
bool InputServer::TranslateEvents( MessageQueue* pcEvents )
{
	int32 nCount = pcEvents->GetMessageCount();

	for( int32 nIndex = 0; nIndex < nCount; nIndex++ ) {
		Message *pcEvent = pcEvents->FindMessage( nIndex );
		if( pcEvent->GetCode() != M_KEY_DOWN && pcEvent->GetCode() != M_KEY_UP )
			continue;
		bool bDone = false;
		if( pcEvent->FindBool( INPUTSERVER_EVENT_TRANSLATED, &bDone ) == EOK && bDone )
			continue;
		// Qualifiers, locks, keymap and dead keys; also starts/stops key repeat
		TranslateKeyEvent( pcEvent );
		pcEvent->AddBool( INPUTSERVER_EVENT_TRANSLATED, true );
	}
	return true;
}

bool InputServer::FilterEvents( MessageQueue* pcEvents )
{
	//CALLED();
	
	int32 nCount = m_tFilters.GetTabCount();
	int32 nEventCount = pcEvents->GetMessageCount();
	
	InputServerFilter *pcFilter = m_tFilters.GetFirstObj();
	
	while(pcFilter != m_tFilters.End()) {
		// Apply filter identified by nIndex to all messages
		for(int32 nEventIndex = 0; nEventIndex < nEventCount;) {
			FilterEvent(pcFilter, pcEvents, nEventIndex, nEventCount);
		}
		
		pcFilter = m_tFilters.GetNextObj(pcFilter);
	}
	
	return (nEventCount != 0);
}

bool InputServer::DispatchEvents( MessageQueue* pcEvents )
{
	//CALLED();
	
	Message *pcEvent;
	
	//dbprintf("%s: Before loop\n", __PRETTY_FUNCTION__);
	while((pcEvent = pcEvents->NextMessage()) != NULL) {
		//dbprintf("%s: Send message out\n", __PRETTY_FUNCTION__);
		// Send message out; SendMessage() flattens a copy, so the queued
		// event is ours to free
		DispatchEvent(pcEvent);
		delete pcEvent;
	}
	//dbprintf("%s: After loop\n", __PRETTY_FUNCTION__);
	
	return true;
}

void InputServer::FilterEvent( InputServerFilter* pcFilter, MessageQueue* pcEvents,
							   int32& nIndex, int32& nCount )
{
	//CALLED();
	
	Message *pcEvent = pcEvents->FindMessage(nIndex);
	
	MessageList tNewEvents;
	MessageFilterResult eResult = pcFilter->Filter(pcEvent, tNewEvents);
	
	if((eResult == MF_DISCARD_MESSAGE) || (tNewEvents.size() > 0)) {
		/* A key-down that is dropped or replaced mustn't go on repeating:
		   TranslateEvents() already started its repeat, and repeats come
		   from the KeyRepeat thread, which doesn't go through the filters. */
		int32 nRawKey;
		if( pcEvent->GetCode() == M_KEY_DOWN && pcEvent->FindInt32( "_raw_key", &nRawKey ) == EOK )
			CancelKeyRepeat( nRawKey );

		// Get rid of the current event, it's not needed.
		// RemoveMessage() deletes it, so no delete here.
		pcEvents->RemoveMessage(pcEvent);
		nCount--;

		if(eResult == MF_DISPATCH_MESSAGE) {
			// Append the filter's events. They go after nCount, so this
			// filter doesn't see them again; nIndex now names the event that
			// followed the removed one.
			for(MessageList::iterator i = tNewEvents.begin(); i != tNewEvents.end(); ++i)
				pcEvents->AddMessage(new Message(*i));
		}
	} else
		nIndex++;
}

status_t InputServer::DispatchEvent( Message* pcEvent )
{
	//CALLED();

	PrepareEvent( pcEvent );

	return(m_pcMessenger->SendMessage(pcEvent));
}

/* Apply the input settings to an event before it goes to the appserver.
 * The appserver takes "delta_move" and "_button" as they arrive; the raw
 * values from the device are kept alongside for anyone who wants them. */
void InputServer::PrepareEvent( Message *pcEvent )
{
	//CALLED();

	switch( pcEvent->GetCode() )
	{
		case M_MOUSE_DOWN:
		case M_MOUSE_UP:
		{
			int32 nButton;
			if( pcEvent->FindInt32( "_button", &nButton ) == EOK )
			{
				pcEvent->AddInt32( INPUTSERVER_EVENT_RAW_BUTTON, nButton );
				if( s_cInputSettings.GetMouseSwapButtons() && ( nButton == 1 || nButton == 2 ) )
				{
					// Swap buttons 1 & 2
					nButton = 3 - nButton;
					pcEvent->RemoveName( "_button" );
					pcEvent->AddInt32( "_button", nButton );
				}
			}
		}
		break;
		case M_MOUSE_MOVED:
		{
			Point cDelta;
			// Absolute pointers ("abs_pos") go straight through
			if( pcEvent->FindPoint( "abs_pos", &cDelta ) == EOK )
				break;
			if( pcEvent->FindPoint( "delta_move", &cDelta ) != EOK )
				break;

			float nSpeed = s_cInputSettings.GetMouseSpeed();
			float nAccel = s_cInputSettings.GetMouseAcceleration();

			pcEvent->AddPoint( INPUTSERVER_EVENT_RAW_DELTA, cDelta );
			pcEvent->AddFloat( INPUTSERVER_EVENT_SPEED, nSpeed );
			pcEvent->AddFloat( INPUTSERVER_EVENT_ACCEL, nAccel );

			// Same formula as the appserver's InputNode::_CalculateMouseMovement()
			cDelta.x = cDelta.x * nSpeed;
			cDelta.y = cDelta.y * nSpeed;

			double vFactor = 1 + sqrt( cDelta.x * cDelta.x + cDelta.y * cDelta.y ) * nAccel;

			cDelta.x = ( cDelta.x > 0 ) ? floor( cDelta.x * vFactor ) : ceil( cDelta.x * vFactor );
			cDelta.y = ( cDelta.y > 0 ) ? floor( cDelta.y * vFactor ) : ceil( cDelta.y * vFactor );

			pcEvent->RemoveName( "delta_move" );
			pcEvent->AddPoint( "delta_move", cDelta );
		}
		break;
		case M_KEY_DOWN:
		case M_KEY_UP:
		{
			// Normally done by TranslateEvents(); here for events a filter added
			bool bDone = false;
			if( pcEvent->FindBool( INPUTSERVER_EVENT_TRANSLATED, &bDone ) != EOK || !bDone )
				TranslateKeyEvent( pcEvent );
		}
		break;
		default:
			break;
	}

	pcEvent->RemoveName( INPUTSERVER_EVENT_TIMESTAMP );
	pcEvent->AddInt64( INPUTSERVER_EVENT_TIMESTAMP, get_system_time() );
}

/* Is the pipeline thread alive and making passes?  *ppzWhy says why not. */
bool InputServer::PipelineHealthy( const char** ppzWhy )
{
	thread_info sInfo;
	bigtime_t nNow = get_system_time();

	if( s_bRestart || s_bQuit )
		return true;		// it's meant to be ending
	if( m_hPipeline < 0 || get_thread_info( m_hPipeline, &sInfo ) < 0 ) {
		*ppzWhy = "the pipeline thread is gone";
		return false;
	}
	if( s_nPipelineBeat != m_nLastBeat ) {
		m_nLastBeat = s_nPipelineBeat;
		m_nLastBeatChange = nNow;
	} else if( nNow - m_nLastBeatChange > PIPELINE_STUCK_AFTER ) {
		*ppzWhy = "the pipeline thread is stuck";
		return false;
	}
	return true;
}

void InputServer::TimerTick( int nID )
{
	const char* pzWhy = "";

	if( nID != PIPELINE_WATCHDOG_TIMER ) {
		Application::TimerTick( nID );
		return;
	}
	if( PipelineHealthy( &pzWhy ) )
		return;
	dbprintf( "inputserver: %s; exiting so it can be restarted\n", pzWhy );
	// Not exit(): its destructors would wait on the dead pipeline.  init
	// sees status 1 and restarts us; any thread left is in our process group.
	_exit( 1 );
}

status_t InputServer::HandleServerMessage( Message* pcMessage )
{
	CALLED();
	
	switch(pcMessage->GetCode()) {
		// server messages
		case M_SERVER_PING: {
			// Answer only while input actually flows (see PipelineHealthy())
			const char* pzWhy = "";
			if( PipelineHealthy( &pzWhy ) )
				os::server_handle_control( pcMessage );
		} break;
		case M_SERVER_RESTART: {
			s_bRestart = true;
			wait_for_thread(m_hPipeline);
			wait_for_thread( m_hKeyRepeat );
			// Under init_server, exit and let init restart us; otherwise
			// main() restarts in-process as before
			if( os::server_started_by_init() )
				s_bQuit = true;
			PostMessage( M_QUIT );
		} break;
		case M_SERVER_SET_DEBUG:
			// The debug switch: CALLED() and SERVER_TRACE() (<servers/libserver/debug.h>)
			os::server_handle_control( pcMessage );
			break;
		case M_SERVER_QUIT: {
			s_bQuit = true;
			wait_for_thread(m_hPipeline);
			wait_for_thread( m_hKeyRepeat );
			PostMessage( M_QUIT );
		} break;
		// default for messages we don't handle
		default: {
			//dbprintf("%s: Inputserver does not understand this 'server' message!\n", __PRETTY_FUNCTION__);
			return -EINVAL;
		}
	}
	
	return EOK;
}

status_t InputServer::HandleNodeMessage( Message* pcMessage )
{
	CALLED();
	
	InputServerDevice *pcOwner;
	FSNode cFNode1;
	FSNode cFNode2;
	String cPath;
	String cPath1;
	String cPath2;
	String cAddon;
	
	switch(pcMessage->GetCode()) {
		// nodemonitor generated messages
		case M_NODE_MONITOR: {
			int32 nEvent = -1;
			pcMessage->FindInt32("event", &nEvent);
			switch(nEvent) {
				case NWEVENT_CREATED: {
					//dbprintf("%s: NWEVENT_CREATED\n", __PRETTY_FUNCTION__);
					
					int64 nDirNode = -1;
					String cName;
					
					pcMessage->FindInt64("dir_node", &nDirNode);
					pcMessage->FindString("name", &cName);
					
					// If a /dev directory triggered the message, figure out which directory
					InputNode *pcNode1 = m_tDevNodes.GetFirstObj();
					
					while(pcNode1 != m_tDevNodes.End()) {
						cFNode1.SetTo(cPath1 = pcNode1->GetPath());
						if(cFNode1.GetInode() == nDirNode) {
							cPath = cPath1;
							break;
						}
						
						pcNode1 = m_tDevNodes.GetNextObj(pcNode1);
					}
	
					// If a /dev directory triggered the message, figure out which directory
					InputNode *pcNode2 = m_tAddonNodes.GetFirstObj();
					
					while(pcNode2 != m_tAddonNodes.End()) {
						cFNode2.SetTo(cPath2 = pcNode2->GetPath());
						if(cFNode2.GetInode() == nDirNode) {
							cPath = cPath2;
							break;
						}
						
						pcNode2 = m_tAddonNodes.GetNextObj(pcNode2);
					}
	
					if(pcNode1 == m_tDevNodes.End() && pcNode2 == m_tAddonNodes.End()) {
						//dbprintf("%s: File is neither an addon nor an input node\n", __PRETTY_FUNCTION__);
						return -EINVAL;
					}
					
					cPath += '/';
					cPath += cName;
					
					// If directory is for addons, determine which type of addon & load it
					if(strstr(cPath.c_str(), "devices") != NULL) {
						//dbprintf("%s: Addon is an InputServerDevice\n", __PRETTY_FUNCTION__);
						
						LoadDevice(cPath);
					}
					if(strstr(cPath.c_str(), "filters") != NULL) {
						//dbprintf("%s: Addon is an InputServerFilter\n", __PRETTY_FUNCTION__);
						
						LoadFilter(cPath);
					}
					if(strstr(cPath.c_str(), "methods") != NULL) {
						//dbprintf("%s: Addon is an InputServerMethod\n", __PRETTY_FUNCTION__);
						
						LoadMethod(cPath);
					}
					
					// If directory is from /dev tree, notify correct InputServerDevice
					if( strstr( cPath.c_str(), INPUT_DEVICE_DIR ) != NULL )
					{
						//dbprintf("%s: Device path is: %s\n", __PRETTY_FUNCTION__, cPath.c_str());
						
						// Find inputnode that contains cPath
						pcNode1 = m_tDevNodes.GetFirstObj();
						
						while(pcNode1 != m_tDevNodes.End()) {
							if(pcNode1->GetPath() == cPath)
								break;
							
							pcNode1 = m_tDevNodes.GetNextObj(pcNode1);
						}
						
						if(pcNode1 == m_tDevNodes.End()) {
							//dbprintf("%s: Input node '%s' not monitored\n", __PRETTY_FUNCTION__, cPath.c_str());
							return -EINVAL;
						}
						
						// Get device reference from inputnode
						InputDeviceRef *pcDevRef = pcNode1->GetDevRef();
						
						// Send message to inputserver device via ControlDevices()
						ControlDevices(pcDevRef->GetName(), pcDevRef->GetType(), M_NODE_MONITOR, pcMessage, pcDevRef->GetCookie());
					}
				} break;
				case NWEVENT_MOVED: {
					//dbprintf("%s: NWEVENT_MOVED\n", __PRETTY_FUNCTION__);
					
					bool bMovedInto = true;
					int32 nDevice = -1;
					String cName;
					String cOldPath;
					String cNewPath;
					String cTempPath;
					
					pcMessage->FindInt32("device", &nDevice);
					pcMessage->FindString("name", &cName);
					pcMessage->FindString("old_path", &cOldPath);
					pcMessage->FindString("new_path", &cNewPath);
					
					//dbprintf("%s: cOldPath = %s\n", __PRETTY_FUNCTION__, cOldPath.c_str());
					//dbprintf("%s: cNewPath = %s\n", __PRETTY_FUNCTION__, cNewPath.c_str());
					
					// Since nothing is moved to/from /dev/*, only addons reach this path
					
					// Find out the direction of the move; if "old_path" is empty, then the file was moved out of the directory					
					if(strstr(cOldPath.c_str(), "/") == NULL)
						bMovedInto = false;
					// Now that we know the direction of the move, look for path in known locations
					if(bMovedInto) {
						// If direction is "in", then just use "old_path" + "name"
						cOldPath += '/';
						cPath = cOldPath + cName;
					} else {
						// If direction is "out", then iterate through addons & strstr() against "name"
												
						// Check the ISD's
						InputServerDevice *pcISD = m_tDevices.GetFirstObj();
						
						while(pcISD != m_tDevices.End()) {
							cTempPath = pcISD->GetPath();
							
							if(strstr(cTempPath.c_str(), cName.c_str()) != NULL) {
								// We've got a match
								cPath = cTempPath;
								break;
							}
							
							pcISD = m_tDevices.GetNextObj(pcISD);
						}
						
						// Check the ISF's
						InputServerFilter *pcISF = m_tFilters.GetFirstObj();
						
						while(pcISF != m_tFilters.End()) {
							cTempPath = pcISF->GetPath();
							
							if(strstr((cTempPath.c_str()), cName.c_str()) != NULL) {
								// We've got a match
								cPath = cTempPath;
								break;
							}
							
							pcISF = m_tFilters.GetNextObj(pcISF);
						}
						
						// Check the ISM's
						InputServerMethod *pcISM = m_tMethods.GetFirstObj();
						
						while(pcISM != m_tMethods.End()) {
							cTempPath = pcISM->GetPath();
							
							if(strstr((cTempPath.c_str()), cName.c_str()) != NULL) {
								// We've got a match
								cPath = cTempPath;
								break;
							}
							
							pcISM = m_tMethods.GetNextObj(pcISM);
						}
										
						if(pcISD == m_tDevices.End() && pcISF == m_tFilters.End() && pcISM == m_tMethods.End()) {
							//dbprintf("%s: File '%s' is not an InputServer addon\n", __PRETTY_FUNCTION__, cName.c_str());
							return -EINVAL;
						}
					}
					
					// If directory is for addons, determine which type of addon & load it
					if(strstr(cPath.c_str(), "devices") != NULL) {
						//dbprintf("%s: Addon is an InputServerDevice\n", __PRETTY_FUNCTION__);
						
						bMovedInto ? LoadDevice(cPath) : UnloadDevice(cPath);
					}
					if(strstr(cPath.c_str(), "filters") != NULL) {
						//dbprintf("%s: Addon is an InputServerFilter\n", __PRETTY_FUNCTION__);
						
						bMovedInto ? LoadFilter(cPath) : UnloadFilter(cPath);
					}
					if(strstr(cPath.c_str(), "methods") != NULL) {
						//dbprintf("%s: Addon is an InputServerMethod\n", __PRETTY_FUNCTION__);
						
						bMovedInto ? LoadMethod(cPath) : UnloadMethod(cPath);
					}			
				} break;
				case NWEVENT_DELETED: {
					//dbprintf("%s: NWEVENT_DELETED\n", __PRETTY_FUNCTION__);
					
					int64 nDirNode = -1;
					String cName;
					
					pcMessage->FindInt64("dir_node", &nDirNode);
					pcMessage->FindString("name", &cName);
					
					// If a /dev directory triggered the message, figure out which directory
					InputNode *pcNode1 = m_tDevNodes.GetFirstObj();
					
					while(pcNode1 != m_tDevNodes.End()) {
						cFNode1.SetTo(cPath1 = pcNode1->GetPath());
						if(cFNode1.GetInode() == nDirNode) {
							cPath = cPath1;
							break;
						}
						
						pcNode1 = m_tDevNodes.GetNextObj(pcNode1);
					}
	
					// If a /dev directory triggered the message, figure out which directory
					InputNode *pcNode2 = m_tAddonNodes.GetFirstObj();
					
					while(pcNode2 != m_tAddonNodes.End()) {
						cFNode2.SetTo(cPath2 = pcNode2->GetPath());
						if(cFNode2.GetInode() == nDirNode) {
							cPath = cPath2;
							break;
						}
						
						pcNode2 = m_tAddonNodes.GetNextObj(pcNode2);
					}
	
					if(pcNode1 == m_tDevNodes.End() && pcNode2 == m_tAddonNodes.End()) {
						//dbprintf("%s: File is neither an addon nor an input node\n", __PRETTY_FUNCTION__);
						return -EINVAL;
					}
					
					cPath += '/';
					cPath += cName;
					
					// If directory is an addon directory, determine type & load it
					if(strstr(cPath.c_str(), "devices") != NULL) {
						//dbprintf("%s: Addon is an InputServerDevice\n", __PRETTY_FUNCTION__);
						
						UnloadDevice(cPath);
					}
					if(strstr(cPath.c_str(), "filters") != NULL) {
						//dbprintf("%s: Addon is an InputServerFilter\n", __PRETTY_FUNCTION__);
						
						UnloadFilter(cPath);
					}
					if(strstr(cPath.c_str(), "methods") != NULL) {
						//dbprintf("%s: Addon is an InputServerMethod\n", __PRETTY_FUNCTION__);
						
						UnloadMethod(cPath);
					}
					
					// If directory is from /dev tree, notify correct InputServerDevice
					if( strstr( cPath.c_str(), INPUT_DEVICE_DIR ) != NULL )
					{
						//dbprintf("%s: Device path is: %s\n", __PRETTY_FUNCTION__, cPath.c_str());
						
						// Find inputnode that contains cPath
						pcNode1 = m_tDevNodes.GetFirstObj();
						
						while(pcNode1 != m_tDevNodes.End()) {
							if(pcNode1->GetPath() == cPath)
								break;
							
							pcNode1 = m_tDevNodes.GetNextObj(pcNode1);
						}
						
						if(pcNode1 == m_tDevNodes.End()) {
							//dbprintf("%s: Input node '%s' not monitored\n", __PRETTY_FUNCTION__, cPath.c_str());
							return -EINVAL;
						}
						
						// Get device reference from inputnode
						InputDeviceRef *pcDevRef = pcNode1->GetDevRef();
						
						// Send message to inputserver device via ControlDevices()
						ControlDevices(pcDevRef->GetName(), pcDevRef->GetType(), M_NODE_MONITOR, pcMessage, pcDevRef->GetCookie());
					}
				} break;
				default:break;
			}
		} break;
		// default for messages we don't handle
		default: {
			//dbprintf("%s: Inputserver does not understand this 'nodemonitor' message!\n", __PRETTY_FUNCTION__);
			return -EINVAL;
		}
	}
	
	return EOK;
}

status_t InputServer::HandleISMessage( Message* pcMessage )
{
	CALLED();
	
	switch(pcMessage->GetCode()) {
		// server messages
		/*case M_SERVER_PING:
		case M_SERVER_RESTART:
		case M_SERVER_QUIT:*/
		case IS_GET_SETTINGS:
		{
			Message cReply;
			cReply.AddObject( INPUTSERVER_SETTINGS_NAME, s_cInputSettings );
			if( s_pcKeymapPath != NULL )
				cReply.AddString( INPUTSERVER_KEYMAP_NAME, *s_pcKeymapPath );
			pcMessage->SendReply( &cReply );
		}
		break;
		case IS_SET_SETTINGS:
		{
			bool bChanged = false;

			InputServerSettings cSettings;
			if( pcMessage->FindObject( INPUTSERVER_SETTINGS_NAME, cSettings ) == EOK )
			{
				s_cInputSettings = cSettings;
				SetKeyRepeatTiming( s_cInputSettings.GetKeyDelay(), s_cInputSettings.GetKeyRepeat() );
				bChanged = true;
			}

			String cKeymapPath;
			if( pcMessage->FindString( INPUTSERVER_KEYMAP_NAME, &cKeymapPath ) == EOK )
			{
				if( LoadKeymap( cKeymapPath ) == EOK )
					bChanged = true;
			}

			if( bChanged )
			{
				SaveConfig();
				SendSettingsToAppserver();
			}
		}
		break;
		case IS_GET_ADDONS:
		{
			Message cReply;
			GetAddons( &cReply );
			pcMessage->SendReply( &cReply );
		}
		break;
		case IS_SET_ADDON_ENABLED:
		{
			int32 nType = -1;
			String cName;
			bool bEnabled = true;
			bool bLoaded = false;
			status_t nError;

			if( pcMessage->FindInt32( INPUTSERVER_ADDON_TYPE, &nType ) != EOK ||
				pcMessage->FindString( INPUTSERVER_ADDON_NAME, &cName ) != EOK ||
				pcMessage->FindBool( INPUTSERVER_ADDON_ENABLED, &bEnabled ) != EOK )
				nError = -EINVAL;
			else
				nError = SetAddonEnabled( ( InputAddonType )nType, cName, bEnabled, &bLoaded );

			if( pcMessage->IsSourceWaiting() )
			{
				Message cReply;
				cReply.AddInt32( "error", nError );
				cReply.AddBool( INPUTSERVER_ADDON_LOADED, bLoaded );
				pcMessage->SendReply( &cReply );
			}
		}
		break;
		// default for messages we don't handle
		default: {
			//dbprintf("%s: Inputserver does not understand this 'inputserver' message!\n", __PRETTY_FUNCTION__);
			return -EINVAL;
		}
	}
	
	return EOK;
}

/* Requests the server leaves to its filters (InputServerFilter::HandleRequest()):
 * the IS_*_SHORTCUT* requests of the shortcuts filter.  Each loaded filter is
 * offered the request until one takes it.  The event queue is locked so the
 * filter list doesn't change and the filter isn't in Filter() meanwhile.
 * The reply always has "error"; -ENOSYS when no filter took it (the shortcuts
 * filter isn't enabled). */
status_t InputServer::HandleFilterRequest( Message* pcMessage )
{
	switch( pcMessage->GetCode() ) {
		case IS_REGISTER_SHORTCUT:
		case IS_UNREGISTER_SHORTCUT:
		case IS_UNREGISTER_SHORTCUTS:
		case IS_GET_SHORTCUTS:
			break;
		default:
			return -EINVAL;
	}

	Message cReply;
	status_t nError = -ENOSYS;

	s_cEventQueue.Lock();
	std::vector<InputServerFilter*> cFilters;
	m_tFilters.GetObjects( cFilters );
	for( uint i = 0; i < cFilters.size(); i++ ) {
		nError = cFilters[i]->HandleRequest( pcMessage, &cReply );
		if( nError != -ENOSYS )
			break;
	}
	s_cEventQueue.Unlock();

	if( pcMessage->IsSourceWaiting() ) {
		cReply.RemoveName( "error" );
		cReply.AddInt32( "error", nError );
		pcMessage->SendReply( &cReply );
	}
	return EOK;
}

status_t InputServer::HandleDeviceMessage( Message* pcMessage )
{
	CALLED();
	
	bool bFound = false;
	
	switch(pcMessage->GetCode()) {
		// device messages
		case M_INPUT_DEVICE: {
			int32 nEvent = -1;
			pcMessage->FindInt32("event", &nEvent);
			switch(nEvent) {
				/* Keyboard notifications */
				case KEY_MAP_CHANGED:
				case KEY_LOCKS_CHANGED:
				case KEY_REPEAT_DELAY_CHANGED:
				case KEY_REPEAT_RATE_CHANGED: {
					InputServerDevice *pcISD = m_tDevices.GetFirstObj();
	
					while(pcISD != m_tDevices.End()) {
						if(pcISD->HasDevice(NULL, DEVICE_KEYBOARD)) {
							bFound = true;
							pcISD->ControlAll(DEVICE_KEYBOARD, NULL, M_INPUT_DEVICE, pcMessage, NULL);
							return EOK;
						}
						pcISD = m_tDevices.GetNextObj(pcISD);
					}
					
					if(pcISD == m_tDevices.End() && !bFound) {
						//dbprintf("%s: No device addons loaded\n", __PRETTY_FUNCTION__);
						return -EINVAL;
					}
				} break;
				 /* Mouse notifications */
				case MOUSE_TYPE_CHANGED:
				case MOUSE_MAP_CHANGED:
				case MOUSE_SPEED_CHANGED:
				case CLICK_SPEED_CHANGED:
				case MOUSE_ACCELERATION_CHANGED: {
					InputServerDevice *pcISD = m_tDevices.GetFirstObj();
	
					while(pcISD != m_tDevices.End()) {
						if(pcISD->HasDevice(NULL, DEVICE_POINTING)) {
							bFound = true;
							pcISD->ControlAll(DEVICE_POINTING, NULL, M_INPUT_DEVICE, pcMessage, NULL);
							return EOK;
						}
						pcISD = m_tDevices.GetNextObj(pcISD);
					}
					
					if(pcISD == m_tDevices.End() && !bFound) {
						//dbprintf("%s: No device addons loaded\n", __PRETTY_FUNCTION__);
						return -EINVAL;
					}
				} break;
			}
		} break;
		// default for messages we don't handle
		default: {
			//dbprintf("%s: Inputserver does not understand this 'device' message!\n", __PRETTY_FUNCTION__);
			return -EINVAL;
		}
	}
	
	return EOK;
}

/* Put the default list of enabled filters from settings.h in a settings object */
static void SetDefaultFilters( os::Settings* pcSettings )
{
	pcSettings->RemoveName( SETTINGS_ENABLED_FILTERS );
	for( int i = 0; DEFAULT_ENABLED_FILTERS[i] != NULL; i++ )
		pcSettings->AddString( SETTINGS_ENABLED_FILTERS, DEFAULT_ENABLED_FILTERS[i] );
}

/* Put the defaults from settings.h in a settings object */
static void SetDefaultConfig( os::Settings* pcSettings )
{
	pcSettings->SetString( "keymap", DEFAULT_KEYMAP );
	pcSettings->SetInt64( "key_delay", DEFAULT_KEY_DELAY );
	pcSettings->SetInt64( "key_repeat", DEFAULT_KEY_REPEAT );
	pcSettings->SetInt64( "doubleclick_delay", DEFAULT_DOUBLECLICK_DELAY );
	pcSettings->SetFloat( "mouse_speed", DEFAULT_MOUSE_SPEED );
	pcSettings->SetFloat( "mouse_acceleration", DEFAULT_MOUSE_ACCELERATION );
	pcSettings->SetBool( "mouse_swap_buttons", DEFAULT_MOUSE_SWAP_BUTTONS );
	SetDefaultFilters( pcSettings );
}

status_t InputServer::LoadConfig( void )
{
	CALLED();

	// /system/config/inputserver/ may not be there yet (a fresh install)
	if( os::Directory::Create( INPUTSERVER_CONFIG_DIR, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH ) < 0 )
	{
		dbprintf( "%s: Could not create %s: %s\n", __PRETTY_FUNCTION__, INPUTSERVER_CONFIG_DIR, strerror( errno ) );
	}

	// O_CREAT, so a missing file is created (empty) rather than os::File throwing
	try
	{
		s_pcSettings = new os::Settings( new os::File( INPUTSERVER_SETTINGS_FILE, O_RDWR | O_CREAT ) );
	}
	catch( ... )
	{
		//dbprintf( "%s: Could not open %s: %s; using the defaults\n", __PRETTY_FUNCTION__, INPUTSERVER_SETTINGS_FILE, strerror( errno ) );
		s_pcSettings = new os::Settings( ( os::SeekableIO* )NULL );
	}
	//dbprintf( "Settings file is: %s\n", INPUTSERVER_SETTINGS_FILE );

	// A new (empty) or unreadable file: write the defaults to it
	if( s_pcSettings->Load() != 0 )
	{
		s_pcSettings->MakeEmpty();
		SetDefaultConfig( s_pcSettings );
		if( s_pcSettings->Save() != 0 )
			dbprintf( "%s: Could not write the default settings to %s\n", __PRETTY_FUNCTION__, INPUTSERVER_SETTINGS_FILE );
	}
	else if( s_pcSettings->GetNameInfo( SETTINGS_ENABLED_FILTERS ) < 0 )
	{
		// A settings file from before the filter list: add the default list
		SetDefaultFilters( s_pcSettings );
		if( s_pcSettings->Save() != 0 )
			dbprintf( "%s: Could not add %s to %s\n", __PRETTY_FUNCTION__, SETTINGS_ENABLED_FILTERS, INPUTSERVER_SETTINGS_FILE );
	}

	os::String cKeymap;

	s_pcSettings->FindString( "keymap", &cKeymap );
	if( cKeymap == "" )
		cKeymap = DEFAULT_KEYMAP;

	// Keymap (settings store only the keymap name, as the appserver does)
	String cKeymapPath( KEYMAP_DIR );
	cKeymapPath += "/";
	cKeymapPath += cKeymap;
	LoadKeymap( cKeymapPath );

	s_cInputSettings.SetKeyDelay( s_pcSettings->GetInt64( "key_delay", DEFAULT_KEY_DELAY ) );
	s_cInputSettings.SetKeyRepeat( s_pcSettings->GetInt64( "key_repeat", DEFAULT_KEY_REPEAT ) );
	s_cInputSettings.SetDoubleClickDelay( s_pcSettings->GetInt64( "doubleclick_delay", DEFAULT_DOUBLECLICK_DELAY ) );
	s_cInputSettings.SetDoubleClickTime( ( int32 )s_cInputSettings.GetDoubleClickDelay() );
	s_cInputSettings.SetMouseSpeed( s_pcSettings->GetFloat( "mouse_speed", DEFAULT_MOUSE_SPEED ) );
	s_cInputSettings.SetMouseAcceleration( s_pcSettings->GetFloat( "mouse_acceleration", DEFAULT_MOUSE_ACCELERATION ) );
	s_cInputSettings.SetMouseSwapButtons( s_pcSettings->GetBool( "mouse_swap_buttons", DEFAULT_MOUSE_SWAP_BUTTONS ) );

	SetKeyRepeatTiming( s_cInputSettings.GetKeyDelay(), s_cInputSettings.GetKeyRepeat() );

	return EOK;
}
status_t InputServer::SaveConfig( void )
{
	CALLED();

	if( s_pcSettings == NULL )
		return -EINVAL;

	// Store only the keymap name, as the appserver does
	if( s_pcKeymapPath != NULL )
	{
		const char *pzKeymap = strrchr( s_pcKeymapPath->c_str(), '/' );
		pzKeymap = ( pzKeymap == NULL ) ? s_pcKeymapPath->c_str() : pzKeymap + 1;
		s_pcSettings->SetString( "keymap", pzKeymap );
	}

	s_pcSettings->SetInt64( "key_delay", s_cInputSettings.GetKeyDelay() );
	s_pcSettings->SetInt64( "key_repeat", s_cInputSettings.GetKeyRepeat() );
	s_pcSettings->SetInt64( "doubleclick_delay", s_cInputSettings.GetDoubleClickDelay() );
	s_pcSettings->SetFloat( "mouse_speed", s_cInputSettings.GetMouseSpeed() );
	s_pcSettings->SetFloat( "mouse_acceleration", s_cInputSettings.GetMouseAcceleration() );
	s_pcSettings->SetBool( "mouse_swap_buttons", s_cInputSettings.GetMouseSwapButtons() );

	return s_pcSettings->Save();
}

status_t InputServer::LoadKeymap( const String &cPath )
{
	CALLED();

	keymap *psNewKeymap = NULL;
	FILE *hKeymapFile = fopen( cPath.c_str(), "r" );
	if( hKeymapFile != NULL )
	{
		psNewKeymap = load_keymap( hKeymapFile );
		fclose( hKeymapFile );
	}

	if( psNewKeymap == NULL )
	{
		//dbprintf( "%s: failed to load keymap %s\n", __PRETTY_FUNCTION__, cPath.c_str() );
		// Keep the current keymap; fall back to a copy of the built-in one if there is none
		if( s_psKeymap == NULL )
		{
			keymap *psDefault = ( keymap * )malloc( sizeof( g_sDefaultKeyMap ) );
			if( psDefault != NULL )
			{
				memcpy( psDefault, &g_sDefaultKeyMap, sizeof( g_sDefaultKeyMap ) );
				g_cKeymapGate.Lock();
				g_psKeymap = s_psKeymap = psDefault;
				g_cKeymapGate.Unlock();
				SetInitialLocks( psDefault->m_nLockSetting );
			}
			else
				dbprintf( "%s: no memory for the default keymap!\n", __PRETTY_FUNCTION__ );
		}
		if( s_pcKeymapPath == NULL )
			s_pcKeymapPath = new String( cPath );
		return -ENOENT;
	}

	// The keyboard code (keyboard.cpp) translates with g_psKeymap; both point at
	// the same malloc()ed keymap. Swap under the keymap gate.
	g_cKeymapGate.Lock();
	keymap *psOldKeymap = s_psKeymap;
	g_psKeymap = s_psKeymap = psNewKeymap;
	g_cKeymapGate.Unlock();
	if( psOldKeymap != NULL )
		free( psOldKeymap );
	else
	{
		// First keymap: start with its InitialLocks, which the keyboard device
		// also puts on the LEDs. A later keymap change keeps the current locks,
		// so they stay in step with the LEDs.
		SetInitialLocks( psNewKeymap->m_nLockSetting );
	}

	if( s_pcKeymapPath == NULL )
		s_pcKeymapPath = new String( cPath );
	else
		*s_pcKeymapPath = cPath;

	return EOK;
}

/* ---- Add-ons ----
 *
 * Which add-ons load is kept in the settings (enabled_filters,
 * disabled_devices, disabled_methods; see settings.h). os::AddonManager
 * (libinputserver) reads and writes those lists, here and in the
 * preferences, so both agree. Load*() skip an add-on that is disabled or
 * already loaded. Filters and methods run on the pipeline thread, so they are
 * added and removed with the event queue locked (Pipe() holds it for a
 * whole pass).
 */

bool InputServer::IsAddonEnabled( InputAddonType eType, const String &cPath ) const
{
	return AddonManager::IsEnabled( s_pcSettings, eType, cPath );
}

/* Is the add-on at cPath loaded? Devices are known once they are in
 * m_tDevices (LoadDevice() puts them there; they also register themselves). */
bool InputServer::IsAddonLoaded( InputAddonType eType, const String &cPath )
{
	switch( eType )
	{
		case INPUT_ADDON_DEVICE: {
			std::vector<InputServerDevice*> cDevices;
			m_tDevices.GetObjects( cDevices );
			for( uint i = 0; i < cDevices.size(); i++ )
				if( cDevices[i]->GetPath() == cPath )
					return true;
		} break;
		case INPUT_ADDON_METHOD: {
			std::vector<InputServerMethod*> cMethods;
			m_tMethods.GetObjects( cMethods );
			for( uint i = 0; i < cMethods.size(); i++ )
				if( cMethods[i]->GetPath() == cPath )
					return true;
		} break;
		case INPUT_ADDON_FILTER: {
			std::vector<InputServerFilter*> cFilters;
			m_tFilters.GetObjects( cFilters );
			for( uint i = 0; i < cFilters.size(); i++ )
				if( cFilters[i]->GetPath() == cPath )
					return true;
		} break;
		default:
			break;
	}
	return false;
}

/* The IS_GET_ADDONS reply: every add-on file, enabled or not */
void InputServer::GetAddons( Message *pcReply )
{
	for( int nType = 0; nType < INPUT_ADDON_TYPE_COUNT; nType++ )
	{
		InputAddonType eType = ( InputAddonType )nType;
		std::vector<String> cNames;
		AddonManager::ListDirectory( eType, cNames );
		for( uint i = 0; i < cNames.size(); i++ )
		{
			InputAddonInfo cInfo;
			cInfo.m_eType = eType;
			cInfo.m_cName = cNames[i];
			cInfo.m_cPath = String( AddonManager::GetDirectory( eType ) ) + "/" + cNames[i];
			cInfo.m_bEnabled = IsAddonEnabled( eType, cInfo.m_cPath );
			cInfo.m_bLoaded = IsAddonLoaded( eType, cInfo.m_cPath );
			AddonManager::AddToMessage( pcReply, cInfo );
		}
	}
}

/* IS_SET_ADDON_ENABLED: save the setting, then load or unload the add-on */
status_t InputServer::SetAddonEnabled( InputAddonType eType, const String &cName, bool bEnabled, bool *pbLoaded )
{
	*pbLoaded = false;

	if( eType < 0 || eType >= INPUT_ADDON_TYPE_COUNT || cName.empty() ||
		strchr( cName.c_str(), '/' ) != NULL || cName.c_str()[0] == '.' )
		return -EINVAL;

	String cPath = String( AddonManager::GetDirectory( eType ) ) + "/" + cName;

	AddonManager::SetEnabled( s_pcSettings, eType, cName, bEnabled );
	if( s_pcSettings != NULL && s_pcSettings->Save() != 0 )
		dbprintf( "%s: could not save %s\n", __PRETTY_FUNCTION__, INPUTSERVER_SETTINGS_FILE );

	status_t nError = EOK;
	if( bEnabled )
	{
		if( !IsAddonLoaded( eType, cPath ) )
		{
			switch( eType )
			{
				case INPUT_ADDON_DEVICE:	nError = LoadDevice( cPath );	break;
				case INPUT_ADDON_METHOD:	nError = LoadMethod( cPath );	break;
				case INPUT_ADDON_FILTER:	nError = LoadFilter( cPath );	break;
				default:					break;
			}
		}
	}
	else
	{
		if( IsAddonLoaded( eType, cPath ) )
		{
			switch( eType )
			{
				case INPUT_ADDON_DEVICE:	nError = UnloadDevice( cPath );	break;
				case INPUT_ADDON_METHOD:	nError = UnloadMethod( cPath );	break;
				case INPUT_ADDON_FILTER:	nError = UnloadFilter( cPath );	break;
				default:					break;
			}
		}
	}

	*pbLoaded = IsAddonLoaded( eType, cPath );
	return nError;
}

/* Load every add-on of a type (each Load*() skips disabled ones); returns the last error */
status_t InputServer::LoadAllAddons( InputAddonType eType )
{
	std::vector<String> cNames;
	status_t nError = AddonManager::ListDirectory( eType, cNames );
	if( nError < 0 )
		return nError;

	for( uint i = 0; i < cNames.size(); i++ )
	{
		String cPath = String( AddonManager::GetDirectory( eType ) ) + "/" + cNames[i];
		status_t nResult = EOK;
		switch( eType )
		{
			case INPUT_ADDON_DEVICE:	nResult = LoadDevice( cPath );	break;
			case INPUT_ADDON_METHOD:	nResult = LoadMethod( cPath );	break;
			case INPUT_ADDON_FILTER:	nResult = LoadFilter( cPath );	break;
			default:					break;
		}
		if( nResult < 0 )
			nError = nResult;
	}
	return nError;
}

/* Let go of our looper lock while an add-on is stopped and deleted, and take
 * it back after. A filter or method can own a window (Voyeur does): its
 * destructor Terminate()s the window and waits for the window thread, and
 * that thread needs the Application lock to finish (Window::_Cleanup() ->
 * Application::RemoveWindow()). IS_SET_ADDON_ENABLED and the node monitor
 * run in HandleMessage(), which holds that lock, so deleting it there left
 * both threads waiting for each other ("cannot disable voyeur"). */
int InputServer::ReleaseLooperLock()
{
	int nLocks = 0;
	while( GetLockingThread() == get_thread_id( NULL ) && GetLockCount() > 0 )
	{
		Unlock();
		nLocks++;
	}
	return nLocks;
}

void InputServer::RestoreLooperLock( int nLocks )
{
	while( nLocks-- > 0 )
		Lock();
}

status_t InputServer::LoadAllDevices( void )
{
	CALLED();
	return LoadAllAddons( INPUT_ADDON_DEVICE );
}

status_t InputServer::UnloadAllDevices( void )
{
	CALLED();
	
	int nLocks = ReleaseLooperLock();
	
	InputServerDevice *pcISD;
	int32 nLib;
	
	/* Always the first one: GetNextObj() of one that was just removed is
	 * NULL (which crashed here on every quit), and Begin()/End() of an empty
	 * container dereference end() */
	while(!m_tDevices.IsEmpty()) {
		pcISD = m_tDevices.GetFirstObj();
		pcISD->StopAll();
		m_tDevices.Remove(pcISD);
		nLib = pcISD->GetLibHandle();
		delete pcISD;
		
		if( nLib >= 0 )
			unload_library(nLib);
	}
	
	RestoreLooperLock( nLocks );
	return EOK;
}
	
status_t InputServer::LoadDevice( String &cDevice )
{
	CALLED();
	
	InputServerDevice *pcISD = NULL;
	int nLib = -1;
	
	if( !IsAddonEnabled( INPUT_ADDON_DEVICE, cDevice ) ) {
		//dbprintf("%s: ISD '%s' is in %s, not loading it\n", __PRETTY_FUNCTION__, cDevice.c_str(), SETTINGS_DISABLED_DEVICES);
		return EOK;
	}
	if( IsAddonLoaded( INPUT_ADDON_DEVICE, cDevice ) )
		return EOK;
	
	/* Open the isd */
	nLib = load_library(cDevice.c_str(), 0);
	
	if(nLib < 0) {
		//dbprintf("%s: Filed to load ISD '%s'\n", __PRETTY_FUNCTION__, cDevice.c_str());
		return -ESYSCFAILED;
	}
		
	instantiate_input_device *pInitFunc;
	
	/* Get isd init symbol */
	int nError = get_symbol_address(nLib, "init_isd_addon", -1, (void **)&pInitFunc);
	
	if(nError < 0) {
		//dbprintf("%s: ISD '%s' does not export entry point init_isd_addon()\n", __PRETTY_FUNCTION__, cDevice.c_str());
		unload_library( nLib );
		return -EINITFAILED;
	}
	
	/* Try to initialize the device */
	try {
		pcISD = pInitFunc();
	} catch(...) {
		pcISD = NULL;
	}
		
	if(pcISD == NULL) {
		//dbprintf("%s: ISD '%s' does not contain an ISD object\n", __PRETTY_FUNCTION__, cDevice.c_str());
		unload_library(nLib);
		return -EINITFAILED;
	}
	
	if(pcISD->InitCheck() < 0) {
		//dbprintf("%s: ISD '%s' failed InitCheck()\n", __PRETTY_FUNCTION__, cDevice.c_str());
		delete pcISD;
		unload_library(nLib);
		return -EINITFAILED;
	}
	
	// Path and handle first: UnloadDevice() and IsAddonLoaded() find it by path
	pcISD->SetPath(cDevice);
	pcISD->SetLibHandle(nLib);
	// Most devices register themselves; this keeps the ones that don't
	// (and so can be unloaded again). Insert() ignores a duplicate.
	m_tDevices.Insert(pcISD);
	pcISD->StartAll();
	
	return EOK;
}

status_t InputServer::UnloadDevice( String &cDevice )
{
	CALLED();
	
	std::vector<InputServerDevice*> cDevices;
	m_tDevices.GetObjects( cDevices );
	
	InputServerDevice *pcISD = NULL;
	for( uint i = 0; i < cDevices.size(); i++ ) {
		if( cDevices[i]->GetPath() == cDevice ) {
			pcISD = cDevices[i];
			break;
		}
	}
	
	if(pcISD == NULL)
		return -EINVAL;
	
	m_tDevices.Remove(pcISD);
	int32 nLib = pcISD->GetLibHandle();
	int nLocks = ReleaseLooperLock();
	pcISD->StopAll();
	delete pcISD;		// its destructor unregisters it too (a no-op now)
	RestoreLooperLock( nLocks );
	
	if( nLib >= 0 )
		unload_library(nLib);
	
	return EOK;
}

status_t InputServer::LoadAllMethods( void )
{
	CALLED();
	return LoadAllAddons( INPUT_ADDON_METHOD );
}

status_t InputServer::UnloadAllMethods( void )
{
	CALLED();
	
	int nLocks = ReleaseLooperLock();
	
	InputServerMethod *pcISM;
	int32 nLib;
	
	while(!m_tMethods.IsEmpty()) {
		pcISM = m_tMethods.GetFirstObj();
		pcISM->Activate(false);
		m_tMethods.Remove(pcISM);
		if( m_pcActiveMethod == pcISM )
			m_pcActiveMethod = NULL;
		nLib = pcISM->GetLibHandle();
		delete pcISM;
		
		unload_library(nLib);
	}
	
	RestoreLooperLock( nLocks );
	return EOK;
}
	
status_t InputServer::LoadMethod( String &cMethod )
{
	CALLED();
	
	InputServerMethod *pcISM = NULL;
	int nLib = -1;
	
	if( !IsAddonEnabled( INPUT_ADDON_METHOD, cMethod ) ) {
		//dbprintf("%s: ISM '%s' is in %s, not loading it\n", __PRETTY_FUNCTION__, cMethod.c_str(), SETTINGS_DISABLED_METHODS);
		return EOK;
	}
	if( IsAddonLoaded( INPUT_ADDON_METHOD, cMethod ) )
		return EOK;
	
	/* Open the method */
	nLib = load_library(cMethod.c_str(), 0);
	
	if(nLib < 0) {
		//dbprintf("%s: Filed to load ISM '%s'\n", __PRETTY_FUNCTION__, cMethod.c_str());
		return -ESYSCFAILED;
	}
		
	instantiate_input_method *pInitFunc;
	
	/* Get ism init symbol */
	int nError = get_symbol_address(nLib, "init_ism_addon", -1, (void **)&pInitFunc);
	
	if(nError < 0) {
		//dbprintf("%s: ISM '%s' does not export entry point init_ism_addon()\n", __PRETTY_FUNCTION__, cMethod.c_str());
		unload_library(nLib);
		return -EINITFAILED;
	}
	
	/* Try to initialize the method */
	try {
		pcISM = pInitFunc();
	} catch(...) {
		pcISM = NULL;
	}
	
	if(pcISM == NULL) {
		//dbprintf("%s: ISM '%s' does not contain an ISM object\n", __PRETTY_FUNCTION__, cMethod.c_str());
		unload_library(nLib);
		return -EINITFAILED;
	}
	
	if(pcISM->Activate(true) < 0) {
		//dbprintf("%s: ISM '%s' failed to Activate()\n", __PRETTY_FUNCTION__, cMethod.c_str());
		delete pcISM;
		unload_library(nLib);
		return -EINITFAILED;
	}
	
	pcISM->SetPath(cMethod);
	pcISM->SetLibHandle(nLib);
	
	// The pipeline thread walks the methods with the event queue locked
	s_cEventQueue.Lock();
	m_tMethods.Insert(pcISM);
	s_cEventQueue.Unlock();
	
	return EOK;
}

status_t InputServer::UnloadMethod( String &cMethod )
{
	CALLED();
	
	std::vector<InputServerMethod*> cMethods;
	m_tMethods.GetObjects( cMethods );
	
	InputServerMethod *pcISM = NULL;
	for( uint i = 0; i < cMethods.size(); i++ ) {
		if( cMethods[i]->GetPath() == cMethod ) {
			pcISM = cMethods[i];
			break;
		}
	}
	
	if(pcISM == NULL)
		return -EINVAL;
	
	// Out of the pipeline's reach before it goes away
	s_cEventQueue.Lock();
	m_tMethods.Remove(pcISM);
	if( m_pcActiveMethod == pcISM )
		m_pcActiveMethod = NULL;
	s_cEventQueue.Unlock();
	
	int32 nLib = pcISM->GetLibHandle();
	int nLocks = ReleaseLooperLock();
	pcISM->Activate(false);
	delete pcISM;
	RestoreLooperLock( nLocks );
	
	unload_library(nLib);
	
	return EOK;
}

status_t InputServer::LoadAllFilters( void )
{
	CALLED();
	/* LoadFilter() skips the ones that are not enabled in the settings */
	return LoadAllAddons( INPUT_ADDON_FILTER );
}

status_t InputServer::UnloadAllFilters( void )
{
	CALLED();
	
	int nLocks = ReleaseLooperLock();
	
	InputServerFilter *pcISF;
	int32 nLib;
	
	while(!m_tFilters.IsEmpty()) {
		pcISF = m_tFilters.GetFirstObj();
		m_tFilters.Remove(pcISF);
		nLib = pcISF->GetLibHandle();
		delete pcISF;
		
		unload_library(nLib);
	}
	
	RestoreLooperLock( nLocks );
	return EOK;
}
	
status_t InputServer::LoadFilter( String &cFilter )
{
	CALLED();
	
	InputServerFilter *pcISF = NULL;
	int nLib = -1;
	
	if( !IsAddonEnabled( INPUT_ADDON_FILTER, cFilter ) ) {
		//dbprintf("%s: ISF '%s' is not in %s, not loading it\n", __PRETTY_FUNCTION__, cFilter.c_str(), SETTINGS_ENABLED_FILTERS);
		return EOK;
	}
	if( IsAddonLoaded( INPUT_ADDON_FILTER, cFilter ) )
		return EOK;
	
	/* Open the filter */
	nLib = load_library(cFilter.c_str(), 0);
	
	if(nLib < 0) {
		//dbprintf("%s: Filed to load ISF '%s'\n", __PRETTY_FUNCTION__, cFilter.c_str());
		return -ESYSCFAILED;
	}
		
	instantiate_input_filter *pInitFunc;
	
	/* Get the filter's init symbol */
	int nError = get_symbol_address(nLib, "init_isf_addon", -1, (void **)&pInitFunc);
	
	if(nError < 0) {
		//dbprintf("%s: ISF '%s' does not export entry point init_isf_addon()\n", __PRETTY_FUNCTION__, cFilter.c_str());
		unload_library(nLib);
		return -EINITFAILED;
	}
	
	/* Try to initialize the filter */
	try {
		pcISF = pInitFunc();
	} catch(...) {
		pcISF = NULL;
	}
	
	if(pcISF == NULL) {
		//dbprintf("%s: ISF '%s' does not contain an ISF object\n", __PRETTY_FUNCTION__, cFilter.c_str());
		unload_library(nLib);
		return -EINITFAILED;
	}
	
	if(pcISF->InitCheck() < 0) {
		//dbprintf("%s: ISF '%s' failed InitCheck()\n", __PRETTY_FUNCTION__, cFilter.c_str());
		delete pcISF;
		unload_library(nLib);
		return -EINITFAILED;
	}
	
	pcISF->SetPath(cFilter);
	pcISF->SetLibHandle(nLib);
	
	// The pipeline thread walks the filters with the event queue locked
	s_cEventQueue.Lock();
	m_tFilters.Insert(pcISF);
	s_cEventQueue.Unlock();
	
	return EOK;
}

status_t InputServer::UnloadFilter( String &cFilter )
{
	CALLED();
	
	std::vector<InputServerFilter*> cFilters;
	m_tFilters.GetObjects( cFilters );
	
	InputServerFilter *pcISF = NULL;
	for( uint i = 0; i < cFilters.size(); i++ ) {
		if( cFilters[i]->GetPath() == cFilter ) {
			pcISF = cFilters[i];
			break;
		}
	}
	
	if(pcISF == NULL)
		return -EINVAL;
	
	// Out of the pipeline's reach before it goes away
	s_cEventQueue.Lock();
	m_tFilters.Remove(pcISF);
	s_cEventQueue.Unlock();
	
	int32 nLib = pcISF->GetLibHandle();
	int nLocks = ReleaseLooperLock();
	delete pcISF;
	RestoreLooperLock( nLocks );
	
	unload_library(nLib);
	
	return EOK;
}
	
int main( int argc, char **argv )
{
	//dbprintf( "Inputserver Alive %d\n", get_thread_id( NULL ) );

	signal( SIGINT, SIG_IGN );
	signal( SIGQUIT, SIG_IGN );
	signal( SIGTERM, SIG_IGN );
	
	while(!InputServer::IsRestart() && !InputServer::IsQuit())
	{
		if(g_pcInServ)
			delete g_pcInServ;
		
		g_pcInServ = new InputServer();
		
		g_pcInServ->Start();
		
		if(InputServer::IsRestart() && os::server_started_by_init())
			return ( os::SERVER_EXIT_RESTART );	// init restarts us at once
		if(InputServer::IsQuit()) {
			//dbprintf( "WARNING : inputserver shuting down!!!\n" );
			break;
		} else if(InputServer::IsRestart())
			dbprintf( "WARNING : inputserver restarting!!!\n" );
	}
	
	return ( 0 );
}







