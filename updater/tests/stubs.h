#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int usb_sts_type; typedef struct{int x;} usbd_class_handler;
typedef enum {FALSE,TRUE} confirm_state;
#define FLASH_BASE 0x08000000u
#define FLASH_APP_ADDRESS app_addr
extern uint32_t app_addr;
void flash_unlock(void); void flash_lock(void); void flash_sector_erase(uint32_t); void flash_word_program(uint32_t,uint32_t);
void crc_data_reset(void); uint32_t crc_one_word_calculate(uint32_t); uint32_t crc_data_get(void); void delay_ms(int);
#define nvic_irq_disable(x)
#define __NVIC_ClearPendingIRQ(x)
#define crm_periph_clock_enable(a,b)
#define crm_periph_reset(a,b)
#define __set_MSP(x)
