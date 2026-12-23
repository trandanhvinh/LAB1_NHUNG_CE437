/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          :
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum {
    BTN_EVT_NONE = 0,
    BTN_EVT_SHORT_PRESS,
    BTN_EVT_DOUBLE_CLICK,
    BTN_EVT_LONG_PRESS
} ButtonEvent_t;

typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;
    GPIO_PinState pressed_level;

    GPIO_PinState candidate_state;
    GPIO_PinState stable_state;
    uint16_t      stable_count;

    uint32_t      press_time_ms;
    uint32_t      last_repeat_ms;
    uint32_t      release_time_ms;
    uint8_t       long_triggered;
    uint8_t       click_count;
} Button_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define BTN1_PRESSED_LEVEL    GPIO_PIN_RESET
#define BTN2_PRESSED_LEVEL    GPIO_PIN_RESET

#define DEBOUNCE_MS           20U
#define DOUBLE_CLICK_MS       280U
#define LONG_PRESS_MS         500U
#define LONG_REPEAT_MS        500U

#define LED_MODE_COUNT        4U
#define BLINK_MIN_MS          100U
#define BLINK_MAX_MS          2000U
#define BLINK_DEFAULT_MS      500U
#define BLINK_STEP_INC_MS     100U
#define BLINK_STEP_DEC_MS     200U

#define PWM_DUTY_DEFAULT      50U
#define PWM_DUTY_STEP         25U
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
volatile uint32_t g_tick_ms = 0U;

static Button_t btn_user;
static Button_t btn_wakeup;

static uint8_t  led_mode        = 0U;
static uint8_t  led_step        = 0U;
static uint8_t  led_current_mask = 0x00U;
static uint8_t  led_paused      = 0U;
static uint32_t blink_period_ms = BLINK_DEFAULT_MS;
static uint8_t  pwm_duty        = PWM_DUTY_DEFAULT;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void UART_Log(const char *msg);
static void UART_LogStatus(const char *tag);
static void LED_ApplyMask(uint8_t mask, uint8_t duty_percent);
static void LED_UpdateFSM(void);
static void Button_Init(Button_t *btn, GPIO_TypeDef *port, uint16_t pin, GPIO_PinState pressed_level);
static ButtonEvent_t Button_Update1ms(Button_t *btn, uint32_t now_ms);
static void Handle_BtnUser(ButtonEvent_t evt);
static void Handle_BtnWakeup(ButtonEvent_t evt);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void UART_Log(const char *msg)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)msg, (uint16_t)strlen(msg), 50U);
}

static void UART_LogStatus(const char *tag)
{
    char buf[96];
    int len = snprintf(buf, sizeof(buf),
                       "[%lu ms] %s - MODE=%u - PERIOD=%lu ms - DUTY=%u%% - %s\r\n",
                       (unsigned long)g_tick_ms,
                       tag,
                       (unsigned int)led_mode,
                       (unsigned long)blink_period_ms,
                       (unsigned int)pwm_duty,
                       led_paused ? "PAUSED" : "RUN");
    if (len > 0) {
        HAL_UART_Transmit(&huart1, (uint8_t *)buf, (uint16_t)len, 50U);
    }
}

static void LED_ApplyMask(uint8_t mask, uint8_t duty_percent)
{
    HAL_GPIO_WritePin(LED0_GPIO_Port, LED0_Pin, (mask & 0x01U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, (mask & 0x02U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LED2_GPIO_Port, LED2_Pin, (mask & 0x04U) ? GPIO_PIN_SET : GPIO_PIN_RESET);

    uint32_t ccr = 0U;
    if (mask & 0x08U) {
        ccr = ((htim2.Init.Period + 1U) * (uint32_t)duty_percent) / 100U;
    }
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, ccr);
}

static void LED_UpdateFSM(void)
{
    static const uint8_t pingpong_seq[6] = {0x01U, 0x02U, 0x04U, 0x08U, 0x04U, 0x02U};
    //cac trang thai led
    switch (led_mode) {
        case 0U:
            led_current_mask = (led_step & 1U) ? 0x0FU : 0x00U;
            led_step = (uint8_t)((led_step + 1U) % 2U);
            break;

        case 1U:
            led_current_mask = (uint8_t)(1U << led_step);
            led_step = (uint8_t)((led_step + 1U) % 4U);
            break;

        case 2U:
            led_current_mask = (led_step & 1U) ? 0x0AU : 0x05U;
            led_step = (uint8_t)((led_step + 1U) % 2U);
            break;

        case 3U:
        default:
            led_current_mask = pingpong_seq[led_step % 6U];
            led_step = (uint8_t)((led_step + 1U) % 6U);
            break;
    }

    LED_ApplyMask(led_current_mask, pwm_duty);
}

static void Button_Init(Button_t *btn, GPIO_TypeDef *port, uint16_t pin, GPIO_PinState pressed_level)
{
    GPIO_PinState released_level = (pressed_level == GPIO_PIN_RESET) ? GPIO_PIN_SET : GPIO_PIN_RESET;

    btn->port            = port;
    btn->pin             = pin;
    btn->pressed_level   = pressed_level;
    btn->candidate_state = released_level;
    btn->stable_state    = released_level;
    btn->stable_count    = 0U;
    btn->press_time_ms   = 0U;
    btn->last_repeat_ms  = 0U;
    btn->release_time_ms = 0U;
    btn->long_triggered  = 0U;
    btn->click_count     = 0U;
}

static ButtonEvent_t Button_Update1ms(Button_t *btn, uint32_t now_ms)
{
	//chong rung phim
    GPIO_PinState raw = HAL_GPIO_ReadPin(btn->port, btn->pin);
    if (raw == btn->candidate_state) {
        if (btn->stable_count < DEBOUNCE_MS) {
            btn->stable_count++;
        }
    } else {
        btn->candidate_state = raw;
        btn->stable_count = 0U;
    }

    //xac nhạn nhan/nha nut va nhan biet nhay dup 2 lan
    if ((btn->stable_count >= DEBOUNCE_MS) && (btn->candidate_state != btn->stable_state)) {
        btn->stable_state = btn->candidate_state;

        if (btn->stable_state == btn->pressed_level) {
            btn->press_time_ms  = now_ms;
            btn->last_repeat_ms = now_ms;
            btn->long_triggered = 0U;
        } else {
            if (!btn->long_triggered) {
                btn->click_count++;
                btn->release_time_ms = now_ms;
                if (btn->click_count >= 2U) {
                    btn->click_count = 0U;
                    return BTN_EVT_DOUBLE_CLICK;
                }
            }
        }
    }

    //nhan biet nhan giu >=500ms
    if (btn->stable_state == btn->pressed_level) {
        if (!btn->long_triggered) {
            if ((uint32_t)(now_ms - btn->press_time_ms) >= LONG_PRESS_MS) {
                btn->long_triggered = 1U;
                btn->click_count    = 0U;
                btn->last_repeat_ms = now_ms;
                return BTN_EVT_LONG_PRESS;
            }
        } else {
            if ((uint32_t)(now_ms - btn->last_repeat_ms) >= LONG_REPEAT_MS) {
                btn->last_repeat_ms = now_ms;
                return BTN_EVT_LONG_PRESS;
            }
        }
    }

    //nhan biet nhan ngan
    if ((btn->click_count == 1U) &&
        (btn->stable_state != btn->pressed_level) &&
        ((uint32_t)(now_ms - btn->release_time_ms) >= DOUBLE_CLICK_MS)) {
        btn->click_count = 0U;
        return BTN_EVT_SHORT_PRESS;
    }

    return BTN_EVT_NONE;
}

static void Handle_BtnUser(ButtonEvent_t evt)
{
    if (evt == BTN_EVT_SHORT_PRESS) {
        led_mode = (uint8_t)((led_mode + 1U) % LED_MODE_COUNT);
        led_step = 0U;
        UART_LogStatus("BTN1 NGAN (CHUYEN MODE)");
    } else if (evt == BTN_EVT_LONG_PRESS) {
        if (pwm_duty >= 100U) {
            pwm_duty = 0U;
        } else if ((uint16_t)pwm_duty + PWM_DUTY_STEP > 100U) {
            pwm_duty = 100U;
        } else {
            pwm_duty = (uint8_t)(pwm_duty + PWM_DUTY_STEP);
        }
        LED_ApplyMask(led_current_mask, pwm_duty);
        UART_LogStatus("BTN1 DAI (TANG DUTY)");
    } else if (evt == BTN_EVT_DOUBLE_CLICK) {
        led_mode        = 0U;
        led_step        = 0U;
        led_paused      = 0U;
        blink_period_ms = BLINK_DEFAULT_MS;
        pwm_duty        = PWM_DUTY_DEFAULT;
        LED_ApplyMask(led_current_mask, pwm_duty);
        UART_LogStatus("BTN1 NHAY KEP (RESET)");
    }
}

static void Handle_BtnWakeup(ButtonEvent_t evt)
{
    if (evt == BTN_EVT_SHORT_PRESS) {
        if (blink_period_ms + BLINK_STEP_INC_MS <= BLINK_MAX_MS) {
            blink_period_ms += BLINK_STEP_INC_MS;
        } else {
            blink_period_ms = BLINK_MAX_MS;
        }
        UART_LogStatus("BTN2 NGAN (+100ms)");
    } else if (evt == BTN_EVT_LONG_PRESS) {
        if (blink_period_ms > (BLINK_MIN_MS + BLINK_STEP_DEC_MS)) {
            blink_period_ms -= BLINK_STEP_DEC_MS;
        } else {
            blink_period_ms = BLINK_MIN_MS;
        }
        UART_LogStatus("BTN2 DAI (-200ms)");
    } else if (evt == BTN_EVT_DOUBLE_CLICK) {
        led_paused = (uint8_t)!led_paused;
        UART_LogStatus("BTN2 NHAY KEP (DUNG/TIEPTUC)");
    }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  MX_TIM3_Init();
  MX_TIM2_Init();
  /* USER CODE BEGIN 2 */
  Button_Init(&btn_user,   BTN_USER_GPIO_Port,   BTN_USER_Pin,   BTN1_PRESSED_LEVEL);
  Button_Init(&btn_wakeup, BTN_WAKEUP_GPIO_Port, BTN_WAKEUP_Pin, BTN2_PRESSED_LEVEL);
  HAL_TIM_Base_Start_IT(&htim3);
  HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_2);

  LED_UpdateFSM();
  UART_Log("BAT DAU\r\n");
  UART_LogStatus("INIT");

  uint32_t last_sample_ms = g_tick_ms;
  uint32_t last_led_ms    = g_tick_ms;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    uint32_t now_ms = g_tick_ms;
    while ((uint32_t)(now_ms - last_sample_ms) >= 1U) {
        last_sample_ms++;
        Handle_BtnUser(Button_Update1ms(&btn_user, last_sample_ms));
        Handle_BtnWakeup(Button_Update1ms(&btn_wakeup, last_sample_ms));
    }

    if (!led_paused && ((uint32_t)(now_ms - last_led_ms) >= blink_period_ms)) {
        last_led_ms = now_ms;
        LED_UpdateFSM();
    }
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 168;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM3) {
        g_tick_ms++;
    }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @retval None
  */
void assert_failed(uint8_t *file, uint8_t *line)
{
  /* USER CODE BEGIN 6 */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
