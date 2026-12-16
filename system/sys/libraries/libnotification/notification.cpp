#include "./include/notification.h"
#include <util/serverlink.h>

using namespace notification;

class Notification::Private{
public:
    os::ServerLink* m_pcLink;
};

Notification::Notification(){
    m->m_pcLink = new os::ServerLink("notification");
    m_pcInstance = this;
}

Notification* Notification::GetInstance(){
    return m_pcInstance;
}

status_t Notification::SendMessage(os::Message* pcMessage){
    return m->m_pcLink->SendMessage(pcMessage);
}

bool Notification::IsConnected(){
    return m->m_pcLink->IsConnected();
}


status_t Notification::Toast::error(const ToastInfo &){
    
    if (Notification::GetInstance()->IsConnected()){

        os::Message* message = new os::Message();
         return Notification::GetInstance()->SendMessage(message);
    }

    return ECONNREFUSED;
}

status_t Notification::Toast::info(const ToastInfo &){
    if (Notification::GetInstance()->IsConnected()){

        os::Message* message = new os::Message();
        return Notification::GetInstance()->SendMessage(message);
    }

    return ECONNREFUSED;
}


status_t Notification::Toast::warning(const ToastInfo &){
    if (Notification::GetInstance()->IsConnected()){

        os::Message* message = new os::Message();
        return Notification::GetInstance()->SendMessage(message);
    }

    return ECONNREFUSED;
}


status_t Notification::Toast::success(const ToastInfo &){
    if (Notification::GetInstance()->IsConnected()){

        os::Message* message = new os::Message();
        return Notification::GetInstance()->SendMessage(message);
    }

    return ECONNREFUSED;
}

status_t Notification::Toast::notify(const ToastInfo &, Urgency eUrgency){
    if (Notification::GetInstance()->IsConnected()){

        os::Message* message = new os::Message();
        return Notification::GetInstance()->SendMessage(message);
    }

    return ECONNREFUSED;
}




