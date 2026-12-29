#ifndef TELEGRAPH_DISPLAY_H
#define TELEGRAPH_DISPLAY_H

void TelegraphDisplay_Init(void);
void TelegraphDisplay_Write(const unsigned char *data, unsigned int length);
void TelegraphDisplay_ClearText(void);
int TelegraphDisplay_FitsText(const unsigned char *data, unsigned int length);
int TelegraphDisplay_ShowTelegram(const unsigned char *data, unsigned int length);
unsigned int TelegraphDisplay_GetColumns(void);
unsigned int TelegraphDisplay_GetRows(void);

#endif
