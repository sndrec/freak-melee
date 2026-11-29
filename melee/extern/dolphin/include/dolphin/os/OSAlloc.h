#ifndef _DOLPHIN_OSALLOC_H_
#define _DOLPHIN_OSALLOC_H_

#include <dolphin/types.h>

typedef int OSHeapHandle;

typedef struct OSAllocStateRegion {
    void* memory;
    u32 size;
} OSAllocStateRegion;

extern volatile OSHeapHandle __OSCurrHeap;

void * OSAllocFromHeap(int heap, unsigned int size);
void * OSAllocFixed(void * rstart, void * rend);
void OSFreeToHeap(int heap, void * ptr);
int OSSetCurrentHeap(int heap);
void * OSInitAlloc(void * arenaStart, void * arenaEnd, int maxHeaps);
int OSCreateHeap(void * start, void * end);
void OSDestroyHeap(int heap);
void OSAddToHeap(int heap, void * start, void * end);
int OSCheckHeap(int heap);
unsigned int OSReferentSize(void * ptr);
void OSDumpHeap(int heap);
void OSVisitAllocated(void (* visitor)(void *, unsigned int));
BOOL OSGetHeapStateRegion(OSHeapHandle heap, OSAllocStateRegion* region);
BOOL OSGetCurrentHeapStateRegion(OSAllocStateRegion* region);

#define OSAlloc(size) OSAllocFromHeap(__OSCurrHeap, (size))
#define OSFree(ptr)   OSFreeToHeap(__OSCurrHeap, (ptr))

#endif
