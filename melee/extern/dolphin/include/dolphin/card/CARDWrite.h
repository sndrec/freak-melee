#ifndef _DOLPHIN_CARDWRITE_H_
#define _DOLPHIN_CARDWRITE_H_

int CARDWriteAsync(struct CARDFileInfo * fileInfo, void * buf, int length, int offset, void (* callback)(int, int));
int CARDWrite(struct CARDFileInfo * fileInfo, void * buf, int length, int offset);

#endif // _DOLPHIN_CARDWRITE_H_
