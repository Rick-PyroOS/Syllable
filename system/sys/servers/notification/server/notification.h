#ifndef __NOTIFICATION__NOTIFICATION__H_
#define __NOTIFICATION__NOTIFICATION__H_

#include <util/string.h>
#include <gui/image.h>


namespace notification{
enum Urgency {
    LOW=1,
    NORMAL=2,
    CRITICAL=3
};


struct Notification{
    os::String name;
    os::String image;
    os::String summary;
    os::String body;
    Urgency urgency;
    int32 timeout;
};
}

#endif
