#ifndef _DOLPHIN_CARDCREATE_H_
#define _DOLPHIN_CARDCREATE_H_

s32 CARDCreateAsync(s32 chan, const char* fileName, u32 size, CARDFileInfo* fileInfo, CARDCallback callback);
int CARDCreate(int chan, char * fileName, unsigned int size, struct CARDFileInfo * fileInfo);

#endif // _DOLPHIN_CARDCREATE_H_
