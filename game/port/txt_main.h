// NEXTDoom: no text screens (Heretic's start-up page); TXT_Init says so
#ifndef PORT_TXT_H
#define PORT_TXT_H
#define TXT_Init() 0
#define TXT_Shutdown() ((void) 0)
#define TXT_GetScreenData() ((unsigned char *) 0)
#define TXT_UpdateScreen() ((void) 0)
#define TXT_GetChar() 0
#define TXT_PutChar(c) ((void) (c))
#define TXT_Puts(s) ((void) (s))
#define TXT_GotoXY(x, y) ((void) (x), (void) (y))
#define TXT_FGColor(c) ((void) 0)
#define TXT_BGColor(c, b) ((void) 0)
#endif
