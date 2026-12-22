/* ----------------------------------------------------------------------------
 * Final project for Embedded Operating Systems (ECOS03), UNIFEI, 2024.2
 *
 * Lighting-control system on the RedPill board (BluePill STM32F103):
 * 8 LEDs, buttons, a potentiometer, a buzzer and a 16x2 LCD, with every
 * function running in a CMSIS-RTOS (Keil RTX) thread.
 *
 * Authors: Gabriel Fazion dos Santos and Thiago de Oliveira Sousa Júnior
 * Version 1.0, November 2024
 *---------------------------------------------------------------------------*/

#include "stm32f10x.h"
#include <cmsis_os.h>
#include "Board_LED.h"
#include <stdbool.h>

// Peripheral pins (bit number within the GPIO port)
// LCD control lines
#define LCD_RS 15 //PA15 (shared with LED4)
#define LCD_EN 12 //PA12
// Buttons (active low)
#define SW1 12  //PB12
#define SW2 13  //PB13
#define SW3 14  //PB14
#define SW4 15  //PB15
#define SW5 5   //PB5
#define SW6 4   //PB4
#define SW7 3   //PB3
#define SW8 3   //PA3
#define SW9 4   //PA4
#define SW10 8  //PB8
#define SW11 9  //PB9
#define SW12 11 //PB11
#define SW13 10 //PB10
#define SW14 7  //PA7
#define SW15 15 //PC15
#define SW16 14 //PC14
#define SW17 13 //PC13
// LEDs
#define LED1 0  //PA0
#define LED2 1  //PA1
#define LED3 2  //PA2
#define LED4 15 //PA15
#define LED5 8  //PA8
#define LED6 6  //PA6
#define LED7 5  //PA5
#define LED8 11 //PA11
// Potentiometer (ADC1 channel 9)
#define POT 1 //PB1
// Buzzer (TIM3 channel 3)
#define BUZ 0 //PB0

// Global state
// Speed smoothing. Times are in ms (osDelay ticks of 1 ms).
volatile float TIME_REAL = 300; 							// Current step time used by the LED modes
volatile float TIME_PSEUDO = 300; 						// Requested step time
volatile float FACTOR = 0.30; // Fraction of the gap closed every 100 ms
// Debounce
#define DEBOUNCE_DELAY 45   									// ms
// State shared between threads
volatile int NUM_LEDS_ATIVOS = 0; // LEDs lit by led_pot(), read by buzzer()
char* FUNC=" 0"; // LCD: active mode
char* BUTTON=" 0 "; // LCD: last button
char* SW="0"; // LCD: switch number of the last button
bool FLAG=false; // true while a mode is on; idle mode threads wait for signal 0x01

// Function prototypes
// LCD
void lcd_putValue(unsigned char value);
void lcd_command(unsigned char cmd);
void lcd_data(unsigned char data);
void lcd_print(char * str);
void lcd_init();
void lcd_atualiza();
// LED modes
void led_par_impar() ;
void led_gray();
void led_pot();
// Buzzer
void buzzer();
void setBuzzerFrequency(uint16_t frequency);
// Button reading
void leitura_funcao();
void leitura_controle();
// Helpers
uint16_t readADC();
void smooth_Time();														
int button_debounce(GPIO_TypeDef *GPIOx, uint16_t pin);


// Thread IDs
osThreadId T_led_par_impar_ID;
osThreadId T_led_gray_ID;
osThreadId T_led_pot_ID;
osThreadId T_buzzer_ID;
osThreadId T_LCD_ID;
osThreadId T_leitura_func_ID;
osThreadId T_leitura_cont_ID;
osThreadId T_smooth_Time_ID;

// Thread definitions: function, priority, instances, stack size (0 = default)
// LED modes
osThreadDef(led_par_impar, osPriorityNormal, 1, 0);
osThreadDef(led_gray, osPriorityNormal, 1, 0);
osThreadDef(led_pot, osPriorityNormal, 1, 0);
// Buzzer and LCD (the LCD thread has the highest priority)
osThreadDef(buzzer, osPriorityAboveNormal, 1, 0);
osThreadDef(lcd_atualiza, osPriorityRealtime, 1, 0);
// Button reading: above the LED threads, so a press is served while a mode runs
osThreadDef(leitura_funcao, osPriorityHigh, 1, 0);
osThreadDef(leitura_controle, osPriorityHigh, 1, 0);
// Speed smoothing
osThreadDef(smooth_Time, osPriorityAboveNormal, 1, 0);

int main (void){
	// Hardware setup
	RCC->APB2ENR |= RCC_APB2ENR_AFIOEN; 					// AFIO clock on, needed to write AFIO->MAPR
	AFIO->MAPR |= AFIO_MAPR_SWJ_CFG_JTAGDISABLE;  // Disable JTAG (SWD stays on) to free PA15, PB3 and PB4 as GPIO
	osDelay(100); 																// Wait 100 ms for the configuration to settle
	RCC->APB2ENR |= 0xFC |(1<<9);									// Clocks for the GPIO ports (bits 2-7) and ADC1 (bit 9)
	ADC1->CR2 = 1;																// ADON = 1: ADC on
	ADC1->CR2 |= (1<<2); 													// CAL = 1: start calibration
	osDelay(1);																		// Wait 1 ms (one tick) for the ADC to settle
	// GPIO modes, 4 bits per pin: 0x3 = push-pull output, 0x4 = floating input
	GPIOA->CRL = 0x43344333; 											// PA3, PA4, PA7: inputs (buttons); PA0-PA2, PA5, PA6: outputs
	GPIOA->CRH = 0x33333333; 											// PA8-PA15: outputs (LEDs and LCD)
	GPIOB->CRL = 0x4444440B;											// PB0: AF push-pull output (TIM3_CH3, buzzer); PB1: analog input (potentiometer); PB2-PB7: inputs
	GPIOB->CRH = 0x44444444; 											// PB8-PB15: inputs (buttons)
	GPIOB->ODR = 0xF000;
	GPIOC->CRH = 0x44444444; 											// PC8-PC15: inputs (buttons)
	GPIOC->ODR = 0xFFFFFFFF;
	GPIOA->ODR &= ~(1<<LED4); 										// LED4 (PA15) off
	
	lcd_init();
	
	osKernelInitialize();
	
	// Create the threads
  T_led_par_impar_ID = osThreadCreate(osThread(led_par_impar), NULL);
	T_led_gray_ID = osThreadCreate(osThread(led_gray), NULL);
	T_led_pot_ID = osThreadCreate(osThread(led_pot), NULL);
	T_buzzer_ID = osThreadCreate(osThread(buzzer), NULL);
	T_LCD_ID = osThreadCreate(osThread(lcd_atualiza),NULL);
	T_leitura_func_ID = osThreadCreate(osThread(leitura_funcao), NULL);
	T_leitura_cont_ID = osThreadCreate(osThread(leitura_controle),NULL);
	T_smooth_Time_ID = osThreadCreate(osThread(smooth_Time), NULL);
	
	
	osKernelStart();
	
	while(1){};
}
// LCD routines (4-bit mode)
void lcd_putValue(unsigned char value)
{
	uint16_t aux;
	aux = 0x0000;
	GPIOA->BRR = (1<<5)|(1<<6)|(1<<8)|(1<<11); /* clear PA5, PA6, PA8, PA11 */
	// High nibble first; bits 3..0 go to D7..D4 on PA11, PA5, PA6, PA8
	aux = value & 0xF0;
	aux = aux>>4;
	GPIOA->BSRR = ((aux&0x0008)<<8) | ((aux&0x0004)<<3) | ((aux&0x0002)<<5) | ((aux&0x0001)<<8);
	
	GPIOA->ODR |= (1<<LCD_EN); /* EN = 1 for H-to-L pulse */
	osDelay(3);			/* make EN pulse wider */
	GPIOA->ODR &= ~ (1<<LCD_EN);	/* EN = 0 for H-to-L pulse */
	osDelay(1);

	GPIOA->BRR = (1<<5)|(1<<6)|(1<<8)|(1<<11); /* clear PA5, PA6, PA8, PA11 */
	// Low nibble, same mapping
	aux = 0x0000;
	aux = value & 0x0F;
	GPIOA->BSRR = ((aux&0x0008)<<8) | ((aux&0x0004)<<3) | ((aux&0x0002)<<5) | ((aux&0x0001)<<8);
	
	GPIOA->ODR |= (1<<LCD_EN); /* EN = 1 for H-to-L pulse */
	osDelay(3);			/* make EN pulse wider */
  GPIOA->ODR &= ~(1<<LCD_EN);	/* EN = 0 for H-to-L pulse */
  osDelay(1);
	
	GPIOA->BRR |=(1<<LCD_RS)|(1<<LED5)|(1<<LED6)|(1<<LED7)|(1<<LED8); // RS and the data pins low again (shared with LED4-LED8)
}

void lcd_command(unsigned char cmd)
{
	GPIOA->ODR &= ~ (1<<LCD_RS);	/* RS = 0 for command */
	lcd_putValue(cmd);
}


void lcd_data(unsigned char data)
{
	GPIOA->ODR |= (1 << LCD_RS);    // RS = 1 for data
  lcd_putValue(data);
}


void lcd_print(char * str)
{
  unsigned char i = 0;

	while(str[i] != 0)
	{
		lcd_data(str[i]);
		i++;
	}
}


// Initialise the LCD and print the start screen
void lcd_init()
{
	osDelay(15);
	osDelay(3);
	lcd_command(0x33); // 0x33, 0x32: switch the LCD to 4-bit mode
	osDelay(5);
	lcd_command(0x32);
	osDelay(3000);
	lcd_command(0x28); // Function set: 4-bit, 2 lines, 5x8 font
	osDelay(3);
	lcd_command(0x0e); // display on, cursor on
	osDelay(3);
	lcd_command(0x01); // display clear
	osDelay(3);
	lcd_command(0x06); // Entry mode: cursor moves right
	osDelay(3);
	lcd_command(0x01);
	lcd_command(0x80); // Line 1, column 1
	lcd_print("FUNCAO");
	lcd_print(FUNC);
	lcd_command(0xC0);  // Line 2, column 1
	lcd_print("BOTAO");
	lcd_print(BUTTON);
	lcd_print("  SW");
	lcd_print(SW);
	osDelay(50);
}
// Thread: every 100 ms, moves TIME_REAL a fraction FACTOR of the way to TIME_PSEUDO,
// so speed changes are gradual
void smooth_Time()
{
	while(1)
	{
		if (TIME_REAL != TIME_PSEUDO)
			TIME_REAL+=((TIME_PSEUDO-TIME_REAL)*FACTOR);
		osDelay(100);
	}
}
// Thread, mode C: odd and even LEDs alternate, and the lit group grows to four LEDs
void led_par_impar() 
{
    unsigned int sequencia[8] = {
        (1 << LED1),
        (1 << LED2),
        (1 << LED1) | (1 << LED3),
        (1 << LED2) | (1 << LED4),
        (1 << LED1) | (1 << LED3) | (1 << LED5),
        (1 << LED2) | (1 << LED4) | (1 << LED6),
        (1 << LED1) | (1 << LED3) | (1 << LED5) | (1 << LED7),
				(1 << LED2) | (1 << LED4) | (1 << LED6) | (1 << LED8)
    };
    int i;
		
		GPIOA->BRR = 0x00000000;
		
    while (1) 
		{
			if(!FLAG)
			{
				GPIOA->ODR = 0x00000000;
				osSignalWait(0x01, osWaitForever);
			}
			else{
        for (i = 0; i < 8; i++) {
            GPIOA->ODR |= sequencia[i];
            osDelay(TIME_REAL);
            GPIOA->ODR &= ~sequencia[i];
						if(!FLAG)
							{
								GPIOA->ODR = 0x00000000;
								break;
							}
        }
			}
    }
}

// Thread, mode D: counts from 0 to 255 in Gray code on the 8 LEDs
void led_gray() 
{
    int num_leds = 8;
    int max_estados = 1 << num_leds;

		unsigned int leds[] = {LED1, LED2, LED3, LED4, LED5, LED6, LED7, LED8};
	
    while (1) 
		{
			if(!FLAG)
			{
				GPIOA->ODR = 0x00000000;
				osSignalWait(0x01, osWaitForever);
			}
			else{
				int i, j;
				
				for (i = 0; i < max_estados; i++) 
				{
							unsigned int estado_gray = i ^ (i >> 1); // Binary to Gray code

							GPIOA->ODR = 0x00000000;
					
							// Light the LEDs whose bits are set
							for (j = 0; j < num_leds; j++)
									if (estado_gray & (1 << j))
											GPIOA->ODR |= (1 << leds[j]);
							osDelay(TIME_REAL);
							if(!FLAG)
							{
								GPIOA->ODR = 0x00000000;
								break;
							}
				 }
				 GPIOA->ODR = 0x00000000;
		}
	}
}

// Thread, modes E and F: potentiometer bar graph; NUM_LEDS_ATIVOS feeds the buzzer thread
void led_pot() 
{
    while (1) 
		{ 
			if(!FLAG)
			{
				GPIOA->ODR = 0x00000000;
				osSignalWait(0x01, osWaitForever);
			}
			else{
				uint16_t ADC_VALUE = readADC();

        GPIOA->ODR = 0x00000000;

        switch (ADC_VALUE/8)// 12-bit reading / 8 = 0-511; one more LED every 57 counts
				{
						case 0 ... 56:
								NUM_LEDS_ATIVOS = 0;
								break;
						case 57 ... 113:
								GPIOA->ODR |= (1 << LED1);
								NUM_LEDS_ATIVOS = 1;
								break;
						case 114 ... 170:
								GPIOA->ODR |= (1 << LED1) | (1 << LED2);
								NUM_LEDS_ATIVOS = 2;
								break;
						case 171 ... 227:
								GPIOA->ODR |= (1 << LED1) | (1 << LED2) | (1 << LED3);
								NUM_LEDS_ATIVOS = 3;
								break;
						case 228 ... 284:
								GPIOA->ODR |= (1 << LED1) | (1 << LED2) | (1 << LED3) | (1 << LED4);
								NUM_LEDS_ATIVOS = 4;
								break;
						case 285 ... 341:
								GPIOA->ODR |= (1 << LED1) | (1 << LED2) | (1 << LED3) | (1 << LED4) | (1 << LED5);
								NUM_LEDS_ATIVOS = 5;
								break;
						case 342 ... 398:
								GPIOA->ODR |= (1 << LED1) | (1 << LED2) | (1 << LED3) | (1 << LED4) | (1 << LED5) | (1 << LED6);
								NUM_LEDS_ATIVOS = 6;
								break;
						case 399 ... 455:
								GPIOA->ODR |= (1 << LED1) | (1 << LED2) | (1 << LED3) | (1 << LED4) |
															(1 << LED5) | (1 << LED6) | (1 << LED7);
								NUM_LEDS_ATIVOS = 7;
								break;
						case 456 ... 512:
								GPIOA->ODR |= (1 << LED1) | (1 << LED2) | (1 << LED3) | (1 << LED4) |
															(1 << LED5) | (1 << LED6) | (1 << LED7) | (1 << LED8);
								NUM_LEDS_ATIVOS = 8;
								break;
						default:
								GPIOA->ODR = 0x00000000;
								NUM_LEDS_ATIVOS = 0;
								break;
				}
				osDelay(100); // Pause between readings
		}
	}
}

// Buzzer tone on PB0 from TIM3 channel 3 in toggle mode; 0 Hz stops it.
// The output toggles once per counter period, so the tone is timer clock / (2 * (ARR + 1)).
void setBuzzerFrequency(uint16_t frequency)
{
    if (frequency == 0) 
    {
        RCC->APB1ENR &= ~(1 << 1);  // TIM3EN = 0: TIM3 clock off
        return;
    }

    RCC->APB1ENR |= (1 << 1);   // TIM3EN = 1: TIM3 clock on
    uint32_t pclk1 = 42000000;  // Timer clock assumed by this calculation: 42 MHz (see README)
    uint32_t prescaler = 1;     // No prescaling: TIM3->PSC keeps its reset value

    uint32_t arr_value = pclk1 / (frequency * prescaler) - 1;

    TIM3->ARR = arr_value;        // 16-bit register: values above 65535 (below about 641 Hz at 42 MHz) are truncated
    TIM3->CCR2 = arr_value / 2;   // Channel 2 output is not enabled, so CCR2 has no effect

    // Channel 3 (PB0) in output-compare toggle mode
    TIM3->CCER = 0x1 << 8;       // CC3E = 1 (bit 8): channel 3 output on; CC3P = 0: active high
    TIM3->CCMR2 = 0x0030;        // CC3S = 00: output; OC3M = 011 (bits 6:4): toggle on match

    TIM3->CR1 = 1;               // CEN = 1: start the counter

    osDelay(10);
}

// Thread, mode F: 1 s tones whose requested pitch (500 Hz to 1.2 kHz) follows the number of lit LEDs
void buzzer() 
{
    while (1) 
    { 
			if(!FLAG)
			{
				GPIOA->ODR = 0x00000000;
				osSignalWait(0x01, osWaitForever);
			}else{
        // NUM_LEDS_ATIVOS is set by the led_pot() thread
        switch (NUM_LEDS_ATIVOS) 
        {
            case 0:
                setBuzzerFrequency(0);
                break;
            case 1:
                setBuzzerFrequency(500);
                break;
            case 2:
                setBuzzerFrequency(600);
                break;
            case 3:
                setBuzzerFrequency(700);
                break;
            case 4:
                setBuzzerFrequency(800);
                break;
            case 5:
                setBuzzerFrequency(900);
                break;
            case 6:
                setBuzzerFrequency(1000);
                break;
            case 7:
                setBuzzerFrequency(1100);
                break;
            case 8:
                setBuzzerFrequency(1200);
                break;
            default:
                setBuzzerFrequency(0);
                break;
        }
        osDelay(1000); // Hold the tone for 1 s
				setBuzzerFrequency(0);
		}
	}
}

// Thread: polls the mode buttons every 300 ms. A press toggles FLAG, signals the
// LCD thread and wakes the mode thread (signal 0x01).
void leitura_funcao()
{
	while(1)
		{
			// Mode C (SW5)
			if (button_debounce(GPIOB, (1 << SW5)))
			{
				FUNC=" 1";
				BUTTON=" C";
				SW="5";
				FLAG=!FLAG;
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				osSignalSet(T_led_par_impar_ID, 0x01);
			}else // Mode D (SW6)
			if (button_debounce(GPIOB, (1 << SW6)))
			{
				FUNC=" 2";
				BUTTON=" D";
				SW="6";
				FLAG=!FLAG;
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				osSignalSet(T_led_gray_ID, 0x01);
			} else // Mode E (SW7)
			if (button_debounce(GPIOB, (1 << SW7)))
			{
				FUNC=" 3";
				BUTTON=" E ";
				SW="7";
				FLAG=!FLAG;
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(110);
				osSignalSet(T_led_pot_ID, 0x01);
			} else // Mode F (SW8): bar and buzzer
			if (button_debounce(GPIOA, (1 << SW8)))
			{
				FUNC=" 4";
				BUTTON=" F";
				SW="8";
				FLAG=!FLAG;
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(150);
				osSignalSet(T_led_pot_ID, 0x01);
				osDelay(150);
				osSignalSet(T_buzzer_ID, 0x01);
			}
			osDelay(300);
		}
}

// Thread: polls the speed buttons every 300 ms and sets the requested step time TIME_PSEUDO (ms)
void leitura_controle()
{
	while(1)
		{
			// Y (SW1): half the step time, twice the speed
			if(button_debounce(GPIOB, (1 << SW1)))
			{
				BUTTON=" Y";
				SW="1";
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				TIME_PSEUDO = TIME_REAL / 2;
			} else
			// A (SW2): double the step time, half the speed
			if(button_debounce(GPIOB, (1 << SW2)))
			{
				BUTTON=" A";
				SW="2";
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				TIME_PSEUDO = TIME_REAL * 2;
			} else
			// X (SW3): 1 s per step
			if(button_debounce(GPIOB, (1 << SW3)))
			{
				BUTTON=" X";
				SW="3";
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				TIME_PSEUDO = 1000;
			} else
			// B (SW4): step time from the potentiometer (0-511 ms)
			if(button_debounce(GPIOB, (1 << SW4)))
			{
				BUTTON=" B";
				SW="4";
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				uint16_t valor = readADC()/8;
				osDelay(30);
				TIME_PSEUDO = valor;
			} else
			// L (SW15): 0.5 s
			if(button_debounce(GPIOC, (1 << SW15)))
			{
				BUTTON=" L";
				SW="15";
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				TIME_PSEUDO = 500;
			} else
			// M (SW16): 2 s
			if(button_debounce(GPIOC, (1 << SW16)))
			{
				BUTTON=" M";
				SW="16";
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				TIME_PSEUDO = 2000;
			} else
			// N (SW17): 10 s
			if(button_debounce(GPIOC, (1 << SW17)))
			{
				BUTTON=" N";
				SW="17";
				osSignalSet(T_LCD_ID, 0x01);
				osDelay(50);
				TIME_PSEUDO = 10000;
			}
			osDelay(300);
		}
}


// Thread: waits for signal 0x01, then redraws both lines (mode on line 1, last button on line 2)
void lcd_atualiza()
{		
		while(true){
			osSignalWait(0x01, osWaitForever);
			if(!FLAG){
				FUNC=" 0";
				BUTTON=" 0 ";
				SW="0";
			}
			lcd_command(0x01);
			lcd_command(0x80); // Line 1, column 1
			lcd_print("FUNCAO");
			lcd_print(FUNC);
			lcd_command(0xC0);  // Line 2, column 1
			lcd_print("BOTAO");
			lcd_print(BUTTON);
			lcd_print("  SW");
			lcd_print(SW);
	}
}

// Reads the potentiometer (PB1, ADC1 channel 9); returns the 12-bit result
uint16_t readADC()
{
	uint16_t ADC_VALUE;
  ADC_VALUE = 0x0000;
	
	ADC1->SQR3 = 9;   										// SQ1 = channel 9 (PB1)
	ADC1->CR2 = 1;    										// ADON is already set: writing 1 again starts a conversion
	ADC1->CR2 |= 2;   										// CONT = 1 (bit 1): continuous conversion
	osDelay(2);
	while ((ADC1->SR & (1 << 1)) == 0); 	// Wait for EOC (SR bit 1)
	osDelay(50);
	ADC_VALUE = ADC1->DR;
	
	return ADC_VALUE;
}
// Returns 1 for a debounced press, after the button is released; 0 if it is not pressed
int button_debounce(GPIO_TypeDef *GPIOx, uint16_t pin)
{
    // Buttons are active low
    if ((GPIOx->IDR & pin) == 0) 
    {
        osDelay(DEBOUNCE_DELAY);  				// Wait out the contact bounce

				while((GPIOx->IDR & pin) == 0){} // Busy-wait for release (no osDelay, so lower-priority threads stall; see README)
            return 1;
    }
    else
    {
        return 0;
    }
}