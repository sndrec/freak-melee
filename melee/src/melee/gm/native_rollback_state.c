#include "native_rollback_state.h"

#ifdef MELEE_NATIVE

#include <stdint.h>

#ifdef _WIN32
#pragma section(".mstate$a", read, write)
#pragma section(".mstate$z", read, write)

__declspec(allocate(".mstate$a")) static uint8_t rollback_state_begin;
__declspec(allocate(".mstate$z")) static uint8_t rollback_state_end;
#else
// Bounds come from tools/linux/mstate.ld, which gathers the .mstate$m input
// sections into one output section.
extern uint8_t fm_mstate_begin;
extern uint8_t fm_mstate_end;
#define rollback_state_begin (*(uint8_t*) (&fm_mstate_begin - 1))
#define rollback_state_end fm_mstate_end
#endif

size_t nativeRollbackState_GetGlobalRegions(NativeRollbackStateRegion* regions,
                                             size_t capacity)
{
    uintptr_t begin = (uintptr_t) &rollback_state_begin + 1;
    uintptr_t end = (uintptr_t) &rollback_state_end;
    if (end <= begin) {
        return 0;
    }
    if (capacity != 0 && regions != NULL) {
        regions[0] = (NativeRollbackStateRegion){
            .memory = (void*) begin,
            .size = end - begin,
        };
    }
    return 1;
}

#endif
