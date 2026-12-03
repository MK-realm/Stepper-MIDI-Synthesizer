/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : MIDI-синтезатор на ЧЕТЫРЕХ шаговых двигателях
  *                   X.STEP = PA6 (TIM3_CH1)
  *                   Y.STEP = PA7 (TIM14_CH1)
  *                   Z.STEP = PC3 (TIM2 Interrupt)
  *                   A.STEP = PA3 (TIM5_CH4)
  *                   ENABLE = PC6 (активный LOW, общий для всех драйверов)
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "usb_device.h"
#include "usbd_midi.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <math.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define MIN_FREQ  20.0f
#define MAX_FREQ  2000.0f
#define OCTAVE_SHIFT -12

// ПИНЫ STEP
#define STEP_X_PIN  GPIO_PIN_6   // PA6 — TIM3_CH1
#define STEP_X_PORT GPIOA
#define STEP_Y_PIN  GPIO_PIN_7   // PA7 — TIM14_CH1
#define STEP_Y_PORT GPIOA
#define STEP_Z_PIN  GPIO_PIN_3   // PC3 — TIM2 Interrupt
#define STEP_Z_PORT GPIOC
#define STEP_A_PIN  GPIO_PIN_3   // PA3 — TIM5_CH4
#define STEP_A_PORT GPIOA

// ПИН ENABLE (активный LOW)
#define EN_PIN      GPIO_PIN_6   // PC6 — ENABLE
#define EN_PORT     GPIOC
#define EN_ON()     HAL_GPIO_WritePin(EN_PORT, EN_PIN, GPIO_PIN_RESET)   // LOW = включить
#define EN_OFF()    HAL_GPIO_WritePin(EN_PORT, EN_PIN, GPIO_PIN_SET)     // HIGH = выключить
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
TIM_HandleTypeDef htim2;   // Для Z.STEP (PC3)
TIM_HandleTypeDef htim3;   // Для X.STEP (PA6)
TIM_HandleTypeDef htim5;   // Для A.STEP (PA3)
TIM_HandleTypeDef htim14;  // Для Y.STEP (PA7)

/* USER CODE BEGIN PV */
uint32_t timer_clock = 0;
uint8_t current_note = 0;
uint8_t current_note2 = 0;
uint8_t current_note3 = 0;
uint8_t current_note4 = 0;
uint8_t note1_active = 0;
uint8_t note2_active = 0;
uint8_t note3_active = 0;
uint8_t note4_active = 0;

float target_freq_1 = 0.0f, current_freq_1 = 0.0f;
float target_freq_2 = 0.0f, current_freq_2 = 0.0f;
float target_freq_3 = 0.0f, current_freq_3 = 0.0f;
float target_freq_4 = 0.0f, current_freq_4 = 0.0f;

// Флаг состояния ENABLE
uint8_t en_enabled = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_TIM2_Init(void);
static void MX_TIM3_Init(void);
static void MX_TIM5_Init(void);
static void MX_TIM14_Init(void);
/* USER CODE BEGIN PFP */
void UpdateTimerClocks(void);
void SetFrequency(float frequency);
void SetFrequency2(float frequency);
void SetFrequency3(float frequency);
void SetFrequency4(float frequency);
void UpdateGlissando(void);
float MidiNoteToFrequency(uint8_t note);
void MIDI_NoteOn(uint8_t channel, uint8_t note, uint8_t velocity);
void MIDI_NoteOff(uint8_t channel, uint8_t note, uint8_t velocity);
void UpdateEnableState(void);
/* USER CODE END PFP */

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  
  UpdateTimerClocks();

  MX_GPIO_Init();
  MX_TIM3_Init();
  MX_TIM14_Init();
  MX_TIM2_Init();
  MX_TIM5_Init();
  MX_USB_DEVICE_Init();

  // Запуск аппаратных PWM
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim14, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim5, TIM_CHANNEL_4);
  
  // Запуск таймера прерываний для Z
  HAL_TIM_Base_Start_IT(&htim2);

  SetFrequency(0);
  SetFrequency2(0);
  SetFrequency3(0);
  SetFrequency4(0);

  // Изначально двигатели ВЫКЛЮЧЕНЫ — не шумят
  EN_OFF();
  en_enabled = 0;

  while (1)
  {
    UpdateGlissando();
    UpdateEnableState();   // < Управление ENABLE
    HAL_Delay(5);
  }
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) Error_Handler();

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK) Error_Handler();
}

static void MX_TIM3_Init(void)
{
  __HAL_RCC_TIM3_CLK_ENABLE();
  TIM_OC_InitTypeDef sConfigOC = {0};

  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 159;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 1000;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  HAL_TIM_Base_Init(&htim3);
  HAL_TIM_PWM_Init(&htim3);

  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 500;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_1);
  HAL_TIM_MspPostInit(&htim3);
}

static void MX_TIM14_Init(void)
{
  __HAL_RCC_TIM14_CLK_ENABLE();
  TIM_OC_InitTypeDef sConfigOC = {0};

  htim14.Instance = TIM14;
  htim14.Init.Prescaler = 159;
  htim14.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim14.Init.Period = 1000;
  htim14.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim14.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  HAL_TIM_Base_Init(&htim14);
  HAL_TIM_PWM_Init(&htim14);

  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 500;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  HAL_TIM_PWM_ConfigChannel(&htim14, &sConfigOC, TIM_CHANNEL_1);
  HAL_TIM_MspPostInit(&htim14);
}

static void MX_TIM5_Init(void)
{
  __HAL_RCC_TIM5_CLK_ENABLE();
  TIM_OC_InitTypeDef sConfigOC = {0};

  htim5.Instance = TIM5;
  htim5.Init.Prescaler = 159;
  htim5.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim5.Init.Period = 1000;
  htim5.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim5.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  HAL_TIM_Base_Init(&htim5);
  HAL_TIM_PWM_Init(&htim5);

  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 500;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  HAL_TIM_PWM_ConfigChannel(&htim5, &sConfigOC, TIM_CHANNEL_4);
  HAL_TIM_MspPostInit(&htim5);
}

static void MX_TIM2_Init(void)
{
  __HAL_RCC_TIM2_CLK_ENABLE();
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 159;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 1000;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  HAL_TIM_Base_Init(&htim2);

  HAL_NVIC_SetPriority(TIM2_IRQn, 2, 0);
  HAL_NVIC_EnableIRQ(TIM2_IRQn);
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  HAL_GPIO_WritePin(GPIOA, STEP_X_PIN | STEP_Y_PIN | STEP_A_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(GPIOC, STEP_Z_PIN | EN_PIN, GPIO_PIN_RESET);

  /* PA6 - X.STEP (TIM3_CH1) */
  GPIO_InitStruct.Pin = STEP_X_PIN;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF2_TIM3;
  HAL_GPIO_Init(STEP_X_PORT, &GPIO_InitStruct);

  /* PA7 - Y.STEP (TIM14_CH1) */
  GPIO_InitStruct.Pin = STEP_Y_PIN;
  GPIO_InitStruct.Alternate = GPIO_AF9_TIM14;
  HAL_GPIO_Init(STEP_Y_PORT, &GPIO_InitStruct);

  /* PA3 - A.STEP (TIM5_CH4) */
  GPIO_InitStruct.Pin = STEP_A_PIN;
  GPIO_InitStruct.Alternate = GPIO_AF2_TIM5;
  HAL_GPIO_Init(STEP_A_PORT, &GPIO_InitStruct);

  /* PC3 - Z.STEP (Software Toggle) */
  GPIO_InitStruct.Pin = STEP_Z_PIN;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Alternate = 0;
  HAL_GPIO_Init(STEP_Z_PORT, &GPIO_InitStruct);

  /* PC6 - ENABLE (активный LOW) */
  GPIO_InitStruct.Pin = EN_PIN;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(EN_PORT, &GPIO_InitStruct);
}

/* USER CODE BEGIN 4 */

void UpdateTimerClocks(void) {
    RCC_ClkInitTypeDef clkCfg;
    uint32_t latency;
    HAL_RCC_GetClockConfig(&clkCfg, &latency);
    timer_clock = HAL_RCC_GetPCLK1Freq();
    if (clkCfg.APB1CLKDivider != RCC_HCLK_DIV1) {
        timer_clock *= 2U; 
    }
}

//-----------------------------------------------------------
//  УПРАВЛЕНИЕ ENABLE — включаем только когда есть активные ноты
//-----------------------------------------------------------
void UpdateEnableState(void) {
    // Проверяем, есть ли хоть одна активная нота
    uint8_t any_note_active = note1_active || note2_active || note3_active || note4_active;

    if (any_note_active && !en_enabled) {
        // Включаем драйверы (LOW)
        EN_ON();
        en_enabled = 1;
    } else if (!any_note_active && en_enabled) {
        // Выключаем драйверы (HIGH) — двигатели не шумят
        EN_OFF();
        en_enabled = 0;
    }
}

//-----------------------------------------------------------
//  ОБРАБОТЧИК ПРЕРЫВАНИЙ TIM2 (для Z.STEP)
//-----------------------------------------------------------
void TIM2_IRQHandler(void) {
    HAL_TIM_IRQHandler(&htim2);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance == TIM2) {
        if (current_freq_3 >= 1.0f) {
            HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_3);
        }
    }
}

//-----------------------------------------------------------
//  УСТАНОВКА ЧАСТОТ (без изменений)
//-----------------------------------------------------------
void SetFrequency(float frequency) {
    if (frequency < 1.0f) { __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0); return; }
    uint32_t tim_base_freq = timer_clock / 160;
    uint32_t period = (uint32_t)(tim_base_freq / frequency);
    if (period > 65535) period = 65535;
    if (period < 2) period = 2;
    __HAL_TIM_SET_AUTORELOAD(&htim3, period - 1);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, period / 2);
    htim3.Instance->EGR = TIM_EGR_UG;
}

void SetFrequency2(float frequency) {
    if (frequency < 1.0f) { __HAL_TIM_SET_COMPARE(&htim14, TIM_CHANNEL_1, 0); return; }
    uint32_t tim_base_freq = timer_clock / 160;
    uint32_t period = (uint32_t)(tim_base_freq / frequency);
    if (period > 65535) period = 65535;
    if (period < 2) period = 2;
    __HAL_TIM_SET_AUTORELOAD(&htim14, period - 1);
    __HAL_TIM_SET_COMPARE(&htim14, TIM_CHANNEL_1, period / 2);
    htim14.Instance->EGR = TIM_EGR_UG;
}

void SetFrequency3(float frequency) {
    if (frequency < 1.0f) {
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_3, GPIO_PIN_RESET);
        __HAL_TIM_SET_AUTORELOAD(&htim2, 65535);
        return;
    }
    uint32_t tim_base_freq = timer_clock / 160;
    uint32_t period = (uint32_t)(tim_base_freq / (2.0f * frequency));
    if (period > 4294967295UL) period = 4294967295UL;
    if (period < 2) period = 2;
    __HAL_TIM_SET_AUTORELOAD(&htim2, period - 1);
    htim2.Instance->EGR = TIM_EGR_UG;
}

void SetFrequency4(float frequency) {
    if (frequency < 1.0f) { __HAL_TIM_SET_COMPARE(&htim5, TIM_CHANNEL_4, 0); return; }
    uint32_t tim_base_freq = timer_clock / 160;
    uint32_t period = (uint32_t)(tim_base_freq / frequency);
    if (period > 65535) period = 65535;
    if (period < 2) period = 2;
    __HAL_TIM_SET_AUTORELOAD(&htim5, period - 1);
    __HAL_TIM_SET_COMPARE(&htim5, TIM_CHANNEL_4, period / 2);
    htim5.Instance->EGR = TIM_EGR_UG;
}

void UpdateGlissando(void) {
    float step = 15.0f;

    if (current_freq_1 < target_freq_1) { current_freq_1 += step; if (current_freq_1 > target_freq_1) current_freq_1 = target_freq_1; SetFrequency(current_freq_1); }
    else if (current_freq_1 > target_freq_1) { current_freq_1 -= step; if (current_freq_1 < target_freq_1) current_freq_1 = target_freq_1; SetFrequency(current_freq_1); }

    if (current_freq_2 < target_freq_2) { current_freq_2 += step; if (current_freq_2 > target_freq_2) current_freq_2 = target_freq_2; SetFrequency2(current_freq_2); }
    else if (current_freq_2 > target_freq_2) { current_freq_2 -= step; if (current_freq_2 < target_freq_2) current_freq_2 = target_freq_2; SetFrequency2(current_freq_2); }

    if (current_freq_3 < target_freq_3) { current_freq_3 += step; if (current_freq_3 > target_freq_3) current_freq_3 = target_freq_3; SetFrequency3(current_freq_3); }
    else if (current_freq_3 > target_freq_3) { current_freq_3 -= step; if (current_freq_3 < target_freq_3) current_freq_3 = target_freq_3; SetFrequency3(current_freq_3); }

    if (current_freq_4 < target_freq_4) { current_freq_4 += step; if (current_freq_4 > target_freq_4) current_freq_4 = target_freq_4; SetFrequency4(current_freq_4); }
    else if (current_freq_4 > target_freq_4) { current_freq_4 -= step; if (current_freq_4 < target_freq_4) current_freq_4 = target_freq_4; SetFrequency4(current_freq_4); }
}

float MidiNoteToFrequency(uint8_t note) {
    int8_t transposed_note = note + OCTAVE_SHIFT;
    float freq = 440.0f * powf(2.0f, (transposed_note - 69) / 12.0f);
    if (freq > MAX_FREQ) freq = MAX_FREQ;
    if (freq < MIN_FREQ) freq = MIN_FREQ;
    return freq;
}

void USBD_MIDI_DataInHandler(uint8_t *usb_rx_buffer, uint32_t usb_rx_buffer_length) {
    uint32_t i = 0;
    while (i + 3 < usb_rx_buffer_length) {
        uint8_t command = usb_rx_buffer[i + 1] >> 4;
        uint8_t channel = usb_rx_buffer[i + 1] & 0x0F;
        uint8_t data1 = usb_rx_buffer[i + 2];
        uint8_t data2 = usb_rx_buffer[i + 3];

        if (command == 0x9 && data2 > 0) {
            MIDI_NoteOn(channel, data1, data2);
        } else if (command == 0x8 || (command == 0x9 && data2 == 0)) {
            MIDI_NoteOff(channel, data1, data2);
        }
        i += 4;
    }
}

void MIDI_NoteOn(uint8_t channel, uint8_t note, uint8_t velocity) {
    if (velocity == 0) { MIDI_NoteOff(channel, note, 0); return; }
    float frequency = MidiNoteToFrequency(note);

    if (!note1_active) { current_note = note; note1_active = 1; target_freq_1 = frequency; }
    else if (!note2_active) { current_note2 = note; note2_active = 1; target_freq_2 = frequency; }
    else if (!note3_active) { current_note3 = note; note3_active = 1; target_freq_3 = frequency; }
    else if (!note4_active) { current_note4 = note; note4_active = 1; target_freq_4 = frequency; }
}

void MIDI_NoteOff(uint8_t channel, uint8_t note, uint8_t velocity) {
    if (current_note == note && note1_active) { current_note = 0; note1_active = 0; target_freq_1 = 0.0f; }
    else if (current_note2 == note && note2_active) { current_note2 = 0; note2_active = 0; target_freq_2 = 0.0f; }
    else if (current_note3 == note && note3_active) { current_note3 = 0; note3_active = 0; target_freq_3 = 0.0f; }
    else if (current_note4 == note && note4_active) { current_note4 = 0; note4_active = 0; target_freq_4 = 0.0f; }
}

/* USER CODE END 4 */

void Error_Handler(void) {
  __disable_irq();
  while (1) {}
}