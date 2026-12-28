#ifndef TEST_STM32_H
#define TEST_STM32_H

#include <stdint.h>

typedef enum { ERROR, SUCCESS } ErrorStatus;
typedef struct { uint16_t SR, DR; } USART_TypeDef;
typedef struct { uint32_t USART_BaudRate; } USART_InitTypeDef;
typedef struct { int GPIO_Pin, GPIO_Speed, GPIO_Mode; } GPIO_InitTypeDef;
extern USART_TypeDef ports[2];
#define USART1 (&ports[0])
#define USART2 (&ports[1])
enum {
    RESET, ENABLE, GPIOA, GPIOB, GPIO_Speed_2MHz, GPIO_Mode_AF_PP,
    GPIO_Mode_IPU, GPIO_Mode_Out_PP, GPIO_Pin_2, GPIO_Pin_3, GPIO_Pin_9,
    GPIO_Pin_10 = 1024, GPIO_Pin_11 = 2048, GPIO_Pin_12 = 4096,
    USART_FLAG_PE = 1, USART_FLAG_FE = 2, USART_FLAG_NE = 4,
    USART_FLAG_ORE = 8, USART_FLAG_RXNE = 32, USART_FLAG_TXE = 128
};
#define RCC_APB1PeriphClockCmd(...) ((void)0)
#define RCC_APB2PeriphClockCmd(...) ((void)0)
#define NVIC_SetPriority(...) ((void)0)
#define NVIC_EnableIRQ(...) ((void)0)
#define USART_ITConfig(...) ((void)0)
#define USART_StructInit(p) ((void)(p))
#define USART_Init(u,p) ((void)(u), (void)(p))
#define USART_Cmd(u,e) ((void)(u))
#define GPIO_Init(g,p) ((void)(p))
#define USART_GetFlagStatus(u,f) ((u)->SR & (f))
#define USART_ReceiveData(u) ((u)->SR = USART_FLAG_TXE, (u)->DR)
void USART_SendData(USART_TypeDef *port, uint16_t data);
void GPIO_SetBits(int port, int pins);
void GPIO_ResetBits(int port, int pins);
#endif
