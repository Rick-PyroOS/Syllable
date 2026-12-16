#ifndef __NOTIFICATION__SERVER_H__
#define __NOTIFICATION__SERVER_H__

#include <servers/libserver/guiserver.h>
#include <util/string.h>
#include <util/message.h>
#include "notification.h"
const os::String SERVER_NAME("notification");


class NotificationServer : public os::GuiServer {
public:
    NotificationServer();
    ~NotificationServer();

private:
    virtual status_t Init();
	virtual void ConfigLoaded();
	virtual void SystemShutdown( os::Message *pcMessage );
	virtual void HandleMessage( os::Message *pcMessage );
	virtual void TimerTick( int nID );
private:
private:
	class Private;
	Private* m;
};

#endif
