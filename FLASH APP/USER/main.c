#include "sys.h"
#include "delay.h"  
#include "usart.h"  
#include "led.h"

int main(void)
{ 
	u8 t=0;	
	SCB->VTOR = FLASH_BASE | 0x10000;//设置偏移量
    USART_Cmd(USART2, ENABLE);                       //使能串口2
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);  //设置系统中断优先级分组2
	delay_init(168);        //初始化延时函数
	uart_init(115200);		//初始化串口波特率为115200
	
	LED_Init();				//初始化LED

		
  	while(1) 
	{		
		t++;
		if((t%20)==0)
        {
            LED0=!LED0;	//每200ms,翻转一次LED0 
            LED1=!LED1;
        }
		delay_ms(10);
	}	
}
