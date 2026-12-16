#ifndef __ASSISTANT__ACTION_H__
#define __ASSISTANT__ACTION_H__

#include <util/shortcutkey.h>
#include <util/string.h>
#include <functional>

namespace assistant{
    struct Action{
            os::String cTitle;
            os::ShortcutKey cKey;
            std::function<void()> onAction;
    };
};

#endif
