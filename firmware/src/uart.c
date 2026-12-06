#include <stdint.h>
#include <stdbool.h>
#include "uart.h"
#include "stm32f1xx_hal.h"

static UART_HandleTypeDef huart1;

/* Receive buffer, filled by the USART1 interrupt. The main loop is sometimes busy for
   more than a millisecond (I2C reads, the PWM reversal ramp) and USART1 has no FIFO:
   without this buffer, bytes of a command that arrives meanwhile would be lost. */
#define UART_RX_BUFFER_SIZE 128U      /* power of two */
static volatile uint8_t rx_buffer[UART_RX_BUFFER_SIZE];
static volatile uint16_t rx_head;     /* written by the interrupt */
static volatile uint16_t rx_tail;     /* written by uart_read */
// huart1                     (UART_HandleTypeDef, your static in uart.c)
//  ├─ Init { BaudRate, ... }  settings
//  ├─ Instance ──────────────► USART1 register block (USART_TypeDef, at a fixed address)
//  │                            ├─ SR    status register (RXNE, ORE, TXE, ...)
//  │                            ├─ DR    data register ◄── the received byte
//  │                            ├─ BRR   baud rate
//  │                            └─ CR1, CR2, CR3   control registers
//  └─ ...                     HAL state

void uart_init(void)
{
    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&huart1) != HAL_OK){
        return;
    }

    rx_head = 0U;
    rx_tail = 0U;
    __HAL_UART_ENABLE_IT(&huart1, UART_IT_RXNE);
    HAL_NVIC_SetPriority(USART1_IRQn, 1U, 0U);   // above SysTick, which only counts and reads encoders
    HAL_NVIC_EnableIRQ(USART1_IRQn);
}

void USART1_IRQHandler(void)
{
    uint32_t status = USART1->SR;
    if ((status & (USART_SR_RXNE | USART_SR_ORE)) != 0U) {
        uint8_t received = (uint8_t)USART1->DR;      // reading SR then DR clears RXNE and ORE
        uint16_t next = (uint16_t)((rx_head + 1U) & (UART_RX_BUFFER_SIZE - 1U));
        if ((status & USART_SR_RXNE) != 0U && next != rx_tail) {   // when full, drop the byte
            rx_buffer[rx_head] = received;
            rx_head = next;
        }
    }
}

//  idle   start  b0  b1  b2  b3  b4  b5  b6  b7  stop   idle
//  ‾‾‾‾‾‾‾|___|‾‾‾|___|‾‾‾|___|‾‾‾|___|‾‾‾|‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾
//   1       0    0   1   0   1   0   1   0   1    1      1
//         |←────────────── ≈ 87 µs at 115200 ─────────→|
//         each bit ≈ 8.7 µs

size_t uart_read(uint8_t* buff, size_t max){
    if(buff==NULL){
        return 0;
    }
    size_t result = 0;
    while(result < max && rx_tail != rx_head){
        buff[result] = rx_buffer[rx_tail];
        rx_tail = (uint16_t)((rx_tail + 1U) & (UART_RX_BUFFER_SIZE - 1U));
        result++;
    }
    return result;
}


void uart_write(const uint8_t* data, size_t len)
{
    HAL_UART_Transmit(&huart1, (uint8_t*)data, (uint16_t)len, 10);  // 10 ms timeout
}


void HAL_UART_MspInit(UART_HandleTypeDef* huart)
{
    if(huart->Instance == USART1){
        __HAL_RCC_USART1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        GPIO_InitTypeDef g = {0};
        g.Pin   = GPIO_PIN_9;               // TX
        g.Mode  = GPIO_MODE_AF_PP;
        g.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(GPIOA, &g);

        g.Pin  = GPIO_PIN_10;               // RX
        g.Mode = GPIO_MODE_INPUT;
        g.Pull = GPIO_PULLUP;
        HAL_GPIO_Init(GPIOA, &g);
    }
}