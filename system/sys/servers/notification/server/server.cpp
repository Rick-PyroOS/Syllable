
#include "server.h"
#include <servers/notification/messages.h>


class NotificationServer::Private{
private:
};

NotificationServer::NotificationServer() : os::GuiServer( SERVER_NAME){
    m = new Private;
}

NotificationServer::~NotificationServer(){

}


status_t NotificationServer::Init()
{
    return EOK;
}

void NotificationServer::ConfigLoaded()
{

}

void NotificationServer::SystemShutdown( os::Message *pcMessage )
{

}


void NotificationServer::HandleMessage( os::Message *pcMessage )
{

    switch (pcMessage->GetCode()){
        case M_NOTIFICATION_ADDED: {
            int32 nUrgency;
            
            if (pcMessage->FindString("name",&cNotification.name) == 0){
                pcMessage->FindString("body",&cNotification.body);
                pcMessage->FindString("summary",&cNotification.summary);
                pcMessage->FindInt32("timeout",&cNotification.timeout);
                pcMessage->FindString("image",&cNotification.image);
                if (pcMessage->FindInt32("urgency",&nUrgency) == 0){
                    cNotification.urgency = static_cast<Urgency>(nUrgency);
                }
                _AddNotification(cNotification);
            }


            break;
        }
        case M_NOTIFICATION_EXPIRED:{
            break;
        }
        case M_NOTIFICATION_CLOSED:{
            break;
        }
    }
}

void NotificationServer::TimerTick( int nID )
{

}
