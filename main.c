#include "main.h"
#include <string.h>
#include <stdio.h>

I2C_HandleTypeDef hi2c1;

/* --- Configuration --- */
#define SECRET_PIN "1234"
#define LCD_ADDR_1 (0x27 << 1)
#define LCD_ADDR_2 (0x3F << 1)
uint8_t lcd_addr = LCD_ADDR_1;

/* --- System States --- */
typedef enum {
    STATE_DISARMED,
    STATE_ARMED,
    STATE_ENTRY_DELAY,
    STATE_ALARM
} SystemState_t;

volatile SystemState_t current_state = STATE_DISARMED;
volatile uint8_t motion_triggered = 0;

char entered_pin[5] = {0};
uint8_t pin_index = 0;
uint8_t wrong_attempts = 0;
uint32_t delay_start_tick = 0;
uint32_t led_blink_tick = 0;

/* --- Function Prototypes --- */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);

/* --- I2C LCD Driver Functions --- */
void LCD_Send_Cmd(char cmd) {
    char data_u = (cmd & 0xf0);
    char data_l = ((cmd << 4) & 0xf0);
    uint8_t data_t[4] = {
        data_u | 0x0C, data_u | 0x08,
        data_l | 0x0C, data_l | 0x08
    };
    HAL_I2C_Master_Transmit(&hi2c1, lcd_addr, data_t, 4, 100);
}

void LCD_Send_Data(char data) {
    char data_u = (data & 0xf0);
    char data_l = ((data << 4) & 0xf0);
    uint8_t data_t[4] = {
        data_u | 0x0D, data_u | 0x09,
        data_l | 0x0D, data_l | 0x09
    };
    HAL_I2C_Master_Transmit(&hi2c1, lcd_addr, data_t, 4, 100);
}

void LCD_Clear(void) {
    LCD_Send_Cmd(0x01);
    HAL_Delay(2);
}

void LCD_Put_Cur(int row, int col) {
    col |= (row == 0) ? 0x80 : 0xC0;
    LCD_Send_Cmd(col);
}

void LCD_Send_String(char *str) {
    while (*str) LCD_Send_Data(*str++);
}

void LCD_Init(void) {
    if (HAL_I2C_IsDeviceReady(&hi2c1, LCD_ADDR_1, 2, 100) == HAL_OK) {
        lcd_addr = LCD_ADDR_1;
    } else if (HAL_I2C_IsDeviceReady(&hi2c1, LCD_ADDR_2, 2, 100) == HAL_OK) {
        lcd_addr = LCD_ADDR_2;
    }
    HAL_Delay(50);
    LCD_Send_Cmd(0x30); HAL_Delay(5);
    LCD_Send_Cmd(0x30); HAL_Delay(1);
    LCD_Send_Cmd(0x30); HAL_Delay(10);
    LCD_Send_Cmd(0x20); HAL_Delay(10);
    LCD_Send_Cmd(0x28); HAL_Delay(1);
    LCD_Send_Cmd(0x08); HAL_Delay(1);
    LCD_Send_Cmd(0x01); HAL_Delay(2);
    LCD_Send_Cmd(0x06); HAL_Delay(1);
    LCD_Send_Cmd(0x0C);
}

/* --- 4x4 Keypad Scanner (Rows: PA0-PA3, Cols: PA4-PA7) --- */
char Keypad_GetKey(void) {
    const char keymap[4][4] = {
        {'1', '2', '3', 'A'},
        {'4', '5', '6', 'B'},
        {'7', '8', '9', 'C'},
        {'*', '0', '#', 'D'}
    };
    uint16_t row_pins[4] = {GPIO_PIN_0, GPIO_PIN_1, GPIO_PIN_2, GPIO_PIN_3};
    uint16_t col_pins[4] = {GPIO_PIN_4, GPIO_PIN_5, GPIO_PIN_6, GPIO_PIN_7};

    for (int r = 0; r < 4; r++) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOA, row_pins[r], GPIO_PIN_RESET);
        HAL_Delay(1);

        for (int c = 0; c < 4; c++) {
            if (HAL_GPIO_ReadPin(GPIOA, col_pins[c]) == GPIO_PIN_RESET) {
                HAL_Delay(20); // Debounce
                while (HAL_GPIO_ReadPin(GPIOA, col_pins[c]) == GPIO_PIN_RESET); // Wait for release
                HAL_GPIO_WritePin(GPIOA, row_pins[r], GPIO_PIN_SET);
                return keymap[r][c];
            }
        }
    }
    return 0;
}

/* --- PIR Motion Interrupt Callback (PB0) --- */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    if (GPIO_Pin == GPIO_PIN_0 && current_state == STATE_ARMED) {
        motion_triggered = 1;
    }
}

void Update_Display_Status(void) {
    LCD_Clear();
    if (current_state == STATE_DISARMED) {
        LCD_Put_Cur(0, 0); LCD_Send_String("SYSTEM DISARMED");
        LCD_Put_Cur(1, 0); LCD_Send_String("Press # to Arm");
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET);    // Relay OFF (Active-LOW)
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);   // Onboard LED OFF
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);  // External LED (PA8) OFF
    } else if (current_state == STATE_ARMED) {
        LCD_Put_Cur(0, 0); LCD_Send_String("SYSTEM ARMED");
        LCD_Put_Cur(1, 0); LCD_Send_String("Monitoring PIR..");
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET); // Onboard LED ON
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);  // External LED (PA8) OFF
    } else if (current_state == STATE_ENTRY_DELAY) {
        LCD_Put_Cur(0, 0); LCD_Send_String("MOTION DETECTED!");
        LCD_Put_Cur(1, 0); LCD_Send_String("PIN: ");
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);    // External LED (PA8) ON
    } else if (current_state == STATE_ALARM) {
        LCD_Put_Cur(0, 0); LCD_Send_String("INTRUDER ALERT!");
        LCD_Put_Cur(1, 0); LCD_Send_String("PIN: ");
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_RESET);  // Relay ON (Triggered)
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);    // External LED (PA8) ON
    }
}

int main(void) {
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_I2C1_Init();

    LCD_Init();
    Update_Display_Status();

    while (1) {
        /* Handle PIR trigger */
        if (motion_triggered) {
            motion_triggered = 0;
            current_state = STATE_ENTRY_DELAY;
            delay_start_tick = HAL_GetTick();
            led_blink_tick = HAL_GetTick();
            pin_index = 0;
            memset(entered_pin, 0, sizeof(entered_pin));
            Update_Display_Status();
        }

        /* Slow blink PA8 during 10-second entry delay + check timeout */
        if (current_state == STATE_ENTRY_DELAY) {
            if ((HAL_GetTick() - led_blink_tick) >= 400) {
                led_blink_tick = HAL_GetTick();
                HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_8);
            }
            if ((HAL_GetTick() - delay_start_tick) > 10000) {
                current_state = STATE_ALARM;
                pin_index = 0;
                memset(entered_pin, 0, sizeof(entered_pin));
                Update_Display_Status();
            }
        }

        /* Fast flash PA8 + onboard LED during ALARM */
        if (current_state == STATE_ALARM) {
            if ((HAL_GetTick() - led_blink_tick) >= 120) {
                led_blink_tick = HAL_GetTick();
                HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
                HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_8);
            }
        }

        /* Read Keypad */
        char key = Keypad_GetKey();
        if (key != 0) {
            if (current_state == STATE_DISARMED) {
                if (key == '#') {
                    current_state = STATE_ARMED;
                    wrong_attempts = 0;
                    Update_Display_Status();
                }
            } else {
                if (key == '*') { // Clear entry
                    pin_index = 0;
                    memset(entered_pin, 0, sizeof(entered_pin));
                    LCD_Put_Cur(1, 5);
                    LCD_Send_String("        ");
                } else if (key >= '0' && key <= '9' && pin_index < 4) {
                    entered_pin[pin_index++] = key;
                    LCD_Put_Cur(1, 4 + pin_index);
                    LCD_Send_Data('*');

                    if (pin_index == 4) {
                        entered_pin[4] = '\0';
                        if (strcmp(entered_pin, SECRET_PIN) == 0) {
                            current_state = STATE_DISARMED;
                            wrong_attempts = 0;
                            LCD_Clear();
                            LCD_Put_Cur(0, 0); LCD_Send_String("ACCESS GRANTED!");
                            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_RESET); // Unlock Relay
                            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET); // LED OFF
                            HAL_Delay(2000);
                            Update_Display_Status();
                        } else {
                            wrong_attempts++;
                            pin_index = 0;
                            memset(entered_pin, 0, sizeof(entered_pin));
                            LCD_Put_Cur(1, 0); LCD_Send_String("WRONG PIN!      ");
                            HAL_Delay(1000);
                            if (wrong_attempts >= 3) {
                                current_state = STATE_ALARM;
                            }
                            Update_Display_Status();
                        }
                    }
                }
            }
        }
    }
}

void SystemClock_Config(void) {
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0);
}

static void MX_I2C1_Init(void) {
    hi2c1.Instance = I2C1;
    hi2c1.Init.ClockSpeed = 100000;
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&hi2c1);
}

static void MX_GPIO_Init(void) {
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET);

    GPIO_InitStruct.Pin = GPIO_PIN_13;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_8;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_0;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_1;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    HAL_NVIC_SetPriority(EXTI0_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

void Error_Handler(void) {
    __disable_irq();
    while (1) {}
}
