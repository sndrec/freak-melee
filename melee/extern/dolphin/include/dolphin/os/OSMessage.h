#ifndef _DOLPHIN_OSMESSAGE_H_
#define _DOLPHIN_OSMESSAGE_H_

#include <dolphin/os/OSThread.h>

#ifdef __cplusplus
extern "C" {
#endif

struct OSMessageQueue {
    struct OSThreadQueue queueSend;
    struct OSThreadQueue queueReceive;
    void * msgArray;
    int msgCount;
    int firstIndex;
    int usedCount;
};

void OSInitMessageQueue(struct OSMessageQueue * mq, void * msgArray, int msgCount);
int OSSendMessage(struct OSMessageQueue * mq, void * msg, int flags);
int OSReceiveMessage(struct OSMessageQueue * mq, void * msg, int flags);
int OSJamMessage(struct OSMessageQueue * mq, void * msg, int flags);

#ifdef __cplusplus
}
#endif

#endif // _DOLPHIN_OSMESSAGE_H_
