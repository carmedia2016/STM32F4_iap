

#include "gpio.h"

/** Pinout Configuration
*/
void MX_GPIO_Init(void)
{
    /* GPIO Ports Clock Enable */
    __HAL_RCC_GPIOA_CLK_ENABLE();
}

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
