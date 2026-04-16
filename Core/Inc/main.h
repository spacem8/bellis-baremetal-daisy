/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32h7xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define SAI1_MCLK_A_Pin GPIO_PIN_2
#define SAI1_MCLK_A_GPIO_Port GPIOE
#define ENC3_A_Pin GPIO_PIN_8
#define ENC3_A_GPIO_Port GPIOB
#define APA106_DATA_Pin GPIO_PIN_5
#define APA106_DATA_GPIO_Port GPIOB
#define ENC2_SW_Pin GPIO_PIN_4
#define ENC2_SW_GPIO_Port GPIOB
#define ENC3_B_Pin GPIO_PIN_9
#define ENC3_B_GPIO_Port GPIOB
#define ENC3_SW_Pin GPIO_PIN_6
#define ENC3_SW_GPIO_Port GPIOB
#define ENC2_A_Pin GPIO_PIN_11
#define ENC2_A_GPIO_Port GPIOG
#define ENC2_B_Pin GPIO_PIN_10
#define ENC2_B_GPIO_Port GPIOG
#define ENC1_A_Pin GPIO_PIN_9
#define ENC1_A_GPIO_Port GPIOG
#define USER_LED_Pin GPIO_PIN_7
#define USER_LED_GPIO_Port GPIOC
#define ENC4_B_Pin GPIO_PIN_0
#define ENC4_B_GPIO_Port GPIOC
#define ENC1_SW_Pin GPIO_PIN_0
#define ENC1_SW_GPIO_Port GPIOA
#define ENC1_B_Pin GPIO_PIN_11
#define ENC1_B_GPIO_Port GPIOD
#define FS_RING_Pin GPIO_PIN_6
#define FS_RING_GPIO_Port GPIOA
#define ENC4_A_Pin GPIO_PIN_3
#define ENC4_A_GPIO_Port GPIOA
#define FS_TIP_Pin GPIO_PIN_7
#define FS_TIP_GPIO_Port GPIOA
#define ENC4_SW_Pin GPIO_PIN_1
#define ENC4_SW_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
