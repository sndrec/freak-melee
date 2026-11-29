#ifndef _DOLPHIN_OSSERIAL_H
#define _DOLPHIN_OSSERIAL_H

#include <dolphin/hw_regs.h>

#define CHAN_NONE -1

#define SI_MAX_CHAN 4

#define SI_COMCSR_IDX 13
#define SI_STATUS_IDX 14

#define SI_COMCSR_TCINT_MASK (1 << 31)
#define SI_COMCSR_TCINTMSK_MASK (1 << 30)
#define SI_COMCSR_COMERR_MASK (1 << 29)
#define SI_COMCSR_RDSTINT_MASK (1 << 28)
#define SI_COMCSR_RDSTINTMSK_MASK (1 << 27)
// 4 bits of padding
#define SI_COMCSR_OUTLNGTH_MASK                                               \
    (1 << 22) | (1 << 21) | (1 << 20) | (1 << 19) | (1 << 18) | (1 << 17) |   \
        (1 << 16)
// 1 bit of padding
#define SI_COMCSR_INLNGTH_MASK                                                \
    (1 << 14) | (1 << 13) | (1 << 12) | (1 << 11) | (1 << 10) | (1 << 9) |    \
        (1 << 8)
// 5 bits of padding
#define SI_COMCSR_CHANNEL_MASK (1 << 2) | (1 << 1)
#define SI_COMCSR_TSTART_MASK (1 << 0)

typedef void (*SITypeAndStatusCallback)(int chan, unsigned int type);

struct SIControl {
    int chan;
    unsigned int poll;
    unsigned int inputBytes;
    void* input;
    void (*callback)(int, unsigned int, struct OSContext*);
};

struct SIPacket {
    int chan;
    void* output;
    unsigned int outputBytes;
    void* input;
    unsigned int inputBytes;
    void (*callback)(int, unsigned int, struct OSContext*);
    long long time;
};

int SIBusy();
BOOL SIIsChanBusy(int chan);
BOOL SIRegisterPollingHandler(__OSInterruptHandler);
BOOL SIUnregisterPollingHandler(__OSInterruptHandler);
void SIInit();
unsigned int SISync();
unsigned int SIGetStatus(int);
void SISetCommand(int chan, unsigned int command);
unsigned int SIGetCommand(int chan);
void SITransferCommands();
unsigned int SISetXY(unsigned int x, unsigned int y);
unsigned int SIEnablePolling(unsigned int poll);
unsigned int SIDisablePolling(unsigned int poll);
int SIGetResponse(int chan, void* data);
int SITransfer(int chan, void* output, unsigned int outputBytes, void* input,
               unsigned int inputBytes,
               void (*callback)(int, unsigned int, struct OSContext*),
               OSTime delay);
unsigned int SIGetType(int chan);
unsigned int SIGetTypeAsync(int chan, SITypeAndStatusCallback callback);

#endif // _DOLPHIN_OSSERIAL_H
