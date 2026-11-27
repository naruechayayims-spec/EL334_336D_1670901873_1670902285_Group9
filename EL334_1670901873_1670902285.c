/*

* EL334 Mini-Project Complete: 3-Mode Calculator + 4-Wire I2C LCD + Auto-Reset Shield

* - Compatible with both ARM Compiler V5 (C90) & V6 (C99) -> 0 Errors, 0 Warnings

* - Wiring on Shield 4x3 Black Header:

*     GND -> GND (Orange)

*     VCC -> +5  (Yellow)

*     SDA -> ~5  (Green  - PTA2)

*     SCL -> ~6  (Blue   - PTC2)

*/
 
#include <MK64F12.h>

#include <stdint.h>

#include <stdbool.h>

#include <stdio.h>
 
#define MASK(x) (1UL << (x))
 
/* 1. Multifunctional Shield Pin Definitions */

#define LATCH_PIN    23  /* PTB23 (Arduino D4) */

#define CLK_PIN      3   /* PTC3  (Arduino D7) */

#define DATA_PIN     12  /* PTC12 (Arduino D8) */
 
#define SW1_PIN      3   /* PTB3  (Arduino A1 - Switch S1) */

#define SW2_PIN      10  /* PTB10 (Arduino A2 - Switch S2) */

#define SW3_PIN      11  /* PTB11 (Arduino A3 - Switch S3) */
 
#define LED1_PIN     1   /* PTD1  (Arduino D13 - LED D1: Mode 1) */

#define LED2_PIN     3   /* PTD3  (Arduino D12 - LED D2: Mode 2) */

#define LED3_PIN     2   /* PTD2  (Arduino D11 - LED D3) */
 
#define BUZZER_PIN   1   /* PTA1  (Arduino D3  - Buzzer) */
 
/* 2. 4-Wire I2C LCD Pins on Shield Header */

#define LCD_SDA_PIN  2   /* PTA2 (Shield ~5 - Green wire) */

#define LCD_SCL_PIN  2   /* PTC2 (Shield ~6 - Blue wire) */

#define LCD_I2C_ADDR 0x27 /* Change to 0x3F if your I2C module uses 0x3F */
 
/* Active-low 7-Segment patterns */

const uint8_t SEGMENTS[10] = {

    0xC0, 0xF9, 0xA4, 0xB0, 0x99,

    0x92, 0x82, 0xF8, 0x80, 0x90

};
 
#define SEG_BLANK    0xFF

#define SEG_CHAR_A   0x88 /* 'A' for '+' */

#define SEG_MINUS    0xBF /* '-' for '-' */

#define SEG_CHAR_H   0x89 /* 'H' for '*' */
 
const uint8_t DIGIT_4_MASKS[4] = { 0xF1, 0xF2, 0xF4, 0xF8 };
 
typedef enum {

    OP_NONE = 0,

    OP_ADD,

    OP_SUB,

    OP_MUL

} Operator_t;
 
/* Calculator State Variables */

volatile uint8_t    currentMode      = 1;

volatile uint8_t    inputStage       = 1;

volatile uint16_t   count            = 0;

volatile int32_t    operand1         = 0;

volatile int32_t    operand2         = 0;

volatile Operator_t currentOp        = OP_NONE;

volatile int32_t    calcResult       = 0;

volatile bool       updateLcdFlag    = false;
 
/* Snapshot variables for safe LCD printing */

int32_t    lcdSnapOp1 = 0;

int32_t    lcdSnapOp2 = 0;

Operator_t lcdSnapOp  = OP_NONE;

int32_t    lcdSnapRes = 0;
 
/* Timing & Control Variables */

volatile uint32_t   sysTickMs        = 0;

volatile uint32_t   btnLockoutMs     = 0;

volatile uint8_t    sw1ClickCount    = 0;

volatile uint32_t   sw1LastClickMs   = 0;

volatile uint32_t   sw2HoldMs        = 0;

volatile bool       sw2AddedTen      = false;

volatile bool       sw2HoldTriggered = false;

volatile bool       buzPulseActive   = false;

volatile uint32_t   buzStartMs       = 0;
 
/* 3. Software I2C Driver on Shield Pins ~5 (PTA2) & ~6 (PTC2) */

void lcd_delay_us(uint32_t us) {

    volatile uint32_t i;

    for (i = 0; i < us * 5; i++) {

        __NOP();

    }

}
 
void sda_high(void) {

    PTA->PDDR &= ~MASK(LCD_SDA_PIN);

}
 
void sda_low(void) {

    PTA->PCOR = MASK(LCD_SDA_PIN);

    PTA->PDDR |= MASK(LCD_SDA_PIN);

}
 
void scl_high(void) {

    PTC->PDDR &= ~MASK(LCD_SCL_PIN);

}
 
void scl_low(void) {

    PTC->PCOR = MASK(LCD_SCL_PIN);

    PTC->PDDR |= MASK(LCD_SCL_PIN);

}
 
void init_SoftI2C(void) {

    SIM->SCGC5 |= SIM_SCGC5_PORTA_MASK | SIM_SCGC5_PORTC_MASK;
 
    PORTA->PCR[LCD_SDA_PIN] = PORT_PCR_MUX(1) | PORT_PCR_PE_MASK | PORT_PCR_PS_MASK;

    PORTC->PCR[LCD_SCL_PIN] = PORT_PCR_MUX(1) | PORT_PCR_PE_MASK | PORT_PCR_PS_MASK;
 
    sda_high();

    scl_high();

}
 
void soft_i2c_start(void) {

    sda_high();

    scl_high();

    lcd_delay_us(5);

    sda_low();

    lcd_delay_us(5);

    scl_low();

    lcd_delay_us(5);

}
 
void soft_i2c_stop(void) {

    sda_low();

    lcd_delay_us(5);

    scl_high();

    lcd_delay_us(5);

    sda_high();

    lcd_delay_us(5);

}
 
void soft_i2c_write_byte(uint8_t byte) {

    int i;

    for (i = 7; i >= 0; i--) {

        if (byte & (1U << i)) {

            sda_high();

        } else {

            sda_low();

        }

        lcd_delay_us(3);

        scl_high();

        lcd_delay_us(5);

        scl_low();

        lcd_delay_us(3);

    }

    /* 9th clock pulse for ACK */

    sda_high();

    lcd_delay_us(3);

    scl_high();

    lcd_delay_us(5);

    scl_low();

    lcd_delay_us(3);

}
 
void lcd_i2c_transmit(uint8_t data) {

    soft_i2c_start();

    soft_i2c_write_byte((uint8_t)(LCD_I2C_ADDR << 1));

    soft_i2c_write_byte(data);

    soft_i2c_stop();

}
 
void lcd_i2c_send_nibble(uint8_t nibble, uint8_t rs) {

    uint8_t data = (nibble & 0xF0) | (rs ? 0x01 : 0x00) | 0x08; /* 0x08 = Backlight ON */

    lcd_i2c_transmit(data | 0x04);  /* E = 1 */

    lcd_delay_us(5);

    lcd_i2c_transmit(data & ~0x04); /* E = 0 */

    lcd_delay_us(50);

}
 
void lcd_send_cmd(uint8_t cmd) {

    lcd_i2c_send_nibble(cmd & 0xF0, 0);

    lcd_i2c_send_nibble((uint8_t)(cmd << 4) & 0xF0, 0);

    if (cmd == 0x01 || cmd == 0x02) {

        lcd_delay_us(2000);

    }

}
 
void lcd_send_char(char c) {

    lcd_i2c_send_nibble((uint8_t)c & 0xF0, 1);

    lcd_i2c_send_nibble((uint8_t)((uint8_t)c << 4) & 0xF0, 1);

}
 
void lcd_print(const char *str) {

    while (*str) {

        lcd_send_char(*str++);

    }

}
 
void lcd_set_cursor(uint8_t row, uint8_t col) {

    lcd_send_cmd((uint8_t)((row == 0 ? 0x80 : 0xC0) + col));

}
 
void init_LCD(void) {

    init_SoftI2C();
 
    lcd_delay_us(50000);

    lcd_i2c_send_nibble(0x30, 0);

    lcd_delay_us(5000);

    lcd_i2c_send_nibble(0x30, 0);

    lcd_delay_us(200);

    lcd_i2c_send_nibble(0x30, 0);

    lcd_i2c_send_nibble(0x20, 0); /* 4-bit I2C mode */
 
    lcd_send_cmd(0x28); /* 4-bit, 2 lines, 5x8 font */

    lcd_send_cmd(0x0C); /* Display ON, Cursor OFF */

    lcd_send_cmd(0x06); /* Entry mode: increment */

    lcd_send_cmd(0x01); /* Clear display */
 
    lcd_set_cursor(0, 0);

    lcd_print("Calculator Ready");

    lcd_set_cursor(1, 0);

    lcd_print("Waiting Input...");

}
 
void display_Result_On_LCD(int32_t op1, Operator_t op, int32_t op2, int32_t res) {

    char line1[17];

    char line2[17];

    char opChar = '+';
 
    if (op == OP_SUB) {

        opChar = '-';

    } else if (op == OP_MUL) {

        opChar = '*';

    }
 
    sprintf(line1, "%ld %c %ld =      ", (long)op1, opChar, (long)op2);

    sprintf(line2, "Ans: %ld        ", (long)res);

    line1[16] = '\0';

    line2[16] = '\0';
 
    lcd_set_cursor(0, 0);

    lcd_print(line1);

    lcd_set_cursor(1, 0);

    lcd_print(line2);

}
 
/* 4. Buzzer Functions (High-Z Input when OFF prevents leakage hum) */

void set_Buzzer_ON(void) {

    PTA->PCOR = MASK(BUZZER_PIN);

    PTA->PDDR |= MASK(BUZZER_PIN);

}
 
void set_Buzzer_OFF(void) {

    PTA->PDDR &= ~MASK(BUZZER_PIN);

}
 
void init_Buzzer(void) {

    SIM->SCGC5 |= SIM_SCGC5_PORTA_MASK;

    PORTA->PCR[BUZZER_PIN] = PORT_PCR_MUX(1);

    set_Buzzer_OFF();

    buzPulseActive = false;

}
 
void start_Result_Buzzer_Pulse(void) {

    buzStartMs     = sysTickMs;

    buzPulseActive = true;

}
 
/* 5. 7-Segment & Mode LED Functions */

void init_7Segment(void) {

    SIM->SCGC5 |= SIM_SCGC5_PORTB_MASK | SIM_SCGC5_PORTC_MASK;
 
    PORTB->PCR[LATCH_PIN] = PORT_PCR_MUX(1);

    PORTC->PCR[CLK_PIN]   = PORT_PCR_MUX(1);

    PORTC->PCR[DATA_PIN]  = PORT_PCR_MUX(1);
 
    PTB->PDDR |= MASK(LATCH_PIN);

    PTC->PDDR |= MASK(CLK_PIN) | MASK(DATA_PIN);
 
    PTB->PCOR = MASK(LATCH_PIN);

    PTC->PCOR = MASK(CLK_PIN);

}
 
void shiftOut_Byte(uint8_t data) {

    int i;

    for (i = 7; i >= 0; i--) {

        if (data & (1U << i)) {

            PTC->PSOR = MASK(DATA_PIN);

        } else {

            PTC->PCOR = MASK(DATA_PIN);

        }

        PTC->PSOR = MASK(CLK_PIN);

        __NOP();

        __NOP();

        PTC->PCOR = MASK(CLK_PIN);

    }

}
 
void showRawDigit4(uint8_t pos, uint8_t segPattern) {

    PTB->PCOR = MASK(LATCH_PIN);

    shiftOut_Byte(segPattern);

    shiftOut_Byte(DIGIT_4_MASKS[pos]);

    PTB->PSOR = MASK(LATCH_PIN);

}
 
void init_Mode_LEDs(void) {

    SIM->SCGC5 |= SIM_SCGC5_PORTD_MASK;
 
    PORTD->PCR[LED1_PIN] = PORT_PCR_MUX(1);

    PORTD->PCR[LED2_PIN] = PORT_PCR_MUX(1);

    PORTD->PCR[LED3_PIN] = PORT_PCR_MUX(1);
 
    PTD->PDDR |= MASK(LED1_PIN) | MASK(LED2_PIN) | MASK(LED3_PIN);

    PTD->PSOR = MASK(LED1_PIN) | MASK(LED2_PIN) | MASK(LED3_PIN);

}
 
void update_Mode_LEDs(uint8_t mode) {

    PTD->PSOR = MASK(LED1_PIN) | MASK(LED2_PIN) | MASK(LED3_PIN);

    if (mode == 1) {

        PTD->PCOR = MASK(LED1_PIN);

    } else if (mode == 2) {

        PTD->PCOR = MASK(LED2_PIN);

    } else if (mode == 3) {

        PTD->PCOR = MASK(LED3_PIN);

    }

}
 
/* 6. Switches Interrupt & PIT Timer */

void init_Switches_Interrupt(void) {

    uint32_t sw_cfg;

    SIM->SCGC5 |= SIM_SCGC5_PORTB_MASK;
 
    sw_cfg = PORT_PCR_MUX(1) | PORT_PCR_PE_MASK | PORT_PCR_PS_MASK | PORT_PCR_IRQC(0xA);

    PORTB->PCR[SW1_PIN] = sw_cfg;

    PORTB->PCR[SW2_PIN] = sw_cfg;

    PORTB->PCR[SW3_PIN] = sw_cfg;
 
    PTB->PDDR &= ~(MASK(SW1_PIN) | MASK(SW2_PIN) | MASK(SW3_PIN));
 
    PORTB->ISFR = MASK(SW1_PIN) | MASK(SW2_PIN) | MASK(SW3_PIN);

    NVIC_SetPriority(PORTB_IRQn, 2);

    NVIC_ClearPendingIRQ(PORTB_IRQn);

    NVIC_EnableIRQ(PORTB_IRQn);

}
 
void PORTB_IRQHandler(void) {

    uint32_t flags;

    volatile uint32_t d;
 
    flags = PORTB->ISFR;

    PORTB->ISFR = flags;
 
    if (btnLockoutMs > 0) {

        return;

    }

    for (d = 0; d < 45000; d++) {

        __NOP();

    }
 
    /* Switch S1 (PTB3): Double-Click toggles Mode 1 <-> Mode 2 */

    if ((flags & MASK(SW1_PIN)) && ((PTB->PDIR & MASK(SW1_PIN)) == 0)) {

        uint32_t dt = sysTickMs - sw1LastClickMs;

        btnLockoutMs = 240;
 
        if (sw1ClickCount == 1 && dt >= 180 && dt <= 650) {

            sw1ClickCount = 0;

            btnLockoutMs = 350;
 
            if (currentMode == 1) {

                if (inputStage == 1) {

                    operand1 = (int32_t)count;

                }

                currentMode = 2;

                update_Mode_LEDs(2);

            } else if (currentMode == 2) {

                inputStage = 2;

                count = 0;

                currentMode = 1;

                update_Mode_LEDs(1);

            }

        } else {

            sw1ClickCount = 1;

            sw1LastClickMs = sysTickMs;

        }

    }

    /* Switch S2 (PTB10) */

    else if ((flags & MASK(SW2_PIN)) && ((PTB->PDIR & MASK(SW2_PIN)) == 0)) {

        btnLockoutMs = 250;

        sw1ClickCount = 0;

        sw2AddedTen = false;
 
        if (currentMode == 1) {

            count = (uint16_t)((count + 10) % 10000);

            sw2AddedTen = true;

        } else if (currentMode == 2) {

            currentOp = OP_SUB;

        }

    }

    /* Switch S3 (PTB11) */

    else if ((flags & MASK(SW3_PIN)) && ((PTB->PDIR & MASK(SW3_PIN)) == 0)) {

        btnLockoutMs = 250;

        sw1ClickCount = 0;
 
        if (currentMode == 1) {

            count = (uint16_t)((count + 1) % 10000);

        } else if (currentMode == 2) {

            currentOp = OP_ADD;

        }

    }

}
 
void init_PIT_Timer(void) {

    SIM->SCGC6 |= SIM_SCGC6_PIT_MASK;

    PIT->MCR = 0x00;
 
    PIT->CHANNEL[0].LDVAL = 20971 - 1; /* 1 ms */

    PIT->CHANNEL[0].TCTRL = PIT_TCTRL_TIE_MASK | PIT_TCTRL_TEN_MASK;
 
    NVIC_SetPriority(PIT0_IRQn, 0);

    NVIC_ClearPendingIRQ(PIT0_IRQn);

    NVIC_EnableIRQ(PIT0_IRQn);

}
 
void PIT0_IRQHandler(void) {

    static uint8_t pos = 0;

    uint32_t elapsed;

    uint8_t patterns[4];
 
    PIT->CHANNEL[0].TFLG = PIT_TFLG_TIF_MASK;

    sysTickMs++;
 
    if (btnLockoutMs > 0) {

        btnLockoutMs--;

    }
 
    /* Rapid Buzzer Beep Handler */

    if (buzPulseActive) {

        elapsed = sysTickMs - buzStartMs;

        if (elapsed < 800) {

            if ((elapsed % 160) < 80) {

                set_Buzzer_ON();

            } else {

                set_Buzzer_OFF();

            }

        } else {

            set_Buzzer_OFF();

            buzPulseActive = false;

        }

    } else {

        set_Buzzer_OFF();

    }
 
    /* Hold S2 for 2 seconds -> Compute, send result to LCD, and AUTO-RESET Shield */

    if ((PTB->PDIR & MASK(SW2_PIN)) == 0) {

        if (!sw2HoldTriggered) {

            sw2HoldMs++;

            if (sw2HoldMs >= 2000) {

                sw2HoldTriggered = true;
 
                if (currentMode == 1 && sw2AddedTen) {

                    count = (count >= 10) ? (uint16_t)(count - 10) : (uint16_t)(10000 + count - 10);

                    sw2AddedTen = false;

                }
 
                operand2 = (int32_t)count;

                if (currentOp == OP_ADD) {

                    calcResult = operand1 + operand2;

                } else if (currentOp == OP_SUB) {

                    calcResult = operand1 - operand2;

                } else if (currentOp == OP_MUL) {

                    calcResult = operand1 * operand2;

                } else {

                    calcResult = operand2;

                }
 
                /* Snapshot values for LCD and trigger update flag */

                lcdSnapOp1    = operand1;

                lcdSnapOp     = currentOp;

                lcdSnapOp2    = operand2;

                lcdSnapRes    = calcResult;

                updateLcdFlag = true;
 
                start_Result_Buzzer_Pulse();
 
                /* Auto-Reset Multifunctional Shield back to Mode 1 (0000) for next input */

                operand1    = 0;

                operand2    = 0;

                currentOp   = OP_NONE;

                count       = 0;

                inputStage  = 1;

                currentMode = 1;

                update_Mode_LEDs(1);

            }

        }

    } else {

        sw2HoldMs = 0;

        sw2HoldTriggered = false;

    }
 
    /* Refresh 4-Digit 7-Segment every 2 ms */

    if ((sysTickMs % 2) == 0) {

        patterns[0] = SEG_BLANK;

        patterns[1] = SEG_BLANK;

        patterns[2] = SEG_BLANK;

        patterns[3] = SEG_BLANK;
 
        if (currentMode == 1) {

            patterns[0] = SEGMENTS[(count / 1000) % 10];

            patterns[1] = SEGMENTS[(count / 100) % 10];

            patterns[2] = SEGMENTS[(count / 10) % 10];

            patterns[3] = SEGMENTS[count % 10];

        } else if (currentMode == 2) {

            if (currentOp == OP_ADD) {

                patterns[3] = SEG_CHAR_A;

            } else if (currentOp == OP_SUB) {

                patterns[3] = SEG_MINUS;

            } else if (currentOp == OP_MUL) {

                patterns[3] = SEG_CHAR_H;

            }

        }
 
        showRawDigit4(pos, patterns[pos]);

        pos = (uint8_t)((pos + 1) & 0x03);

    }

}
 
/* 7. Main Function */

int main(void) {

    init_Buzzer();

    init_7Segment();

    init_Mode_LEDs();

    init_LCD();

    init_Switches_Interrupt();

    init_PIT_Timer();
 
    update_Mode_LEDs(1);
 
    while (1) {

        /* Update LCD safely outside Interrupt when calculation completes */

        if (updateLcdFlag) {

            updateLcdFlag = false;

            display_Result_On_LCD(lcdSnapOp1, lcdSnapOp, lcdSnapOp2, lcdSnapRes);

        }
 
        /* Single-Click S1 timeout evaluation */

        if (sw1ClickCount == 1 && (sysTickMs - sw1LastClickMs) >= 660) {

            sw1ClickCount = 0;

            if (currentMode == 1) {

                count = (count > 0) ? (uint16_t)(count - 1) : 9999;

            } else if (currentMode == 2) {

                currentOp = OP_MUL;

            }

        }

    }

}
 