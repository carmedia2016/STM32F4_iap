
/** @addtogroup STM32F4xx_IAP
  * @{
  */

#include "common.h"
#include "flash_if.h"
#include "menu.h"
#include "ymodem.h"


pFunction Jump_To_Application;
uint32_t JumpAddress;
__IO uint32_t FlashProtection = 0;

uint8_t tab_1024[1024] =
{
    0
};

uint8_t FileName[FILE_NAME_LENGTH];

/* Private function prototypes -----------------------------------------------*/
void SerialDownload(void);
void SerialUpload(void);


/**
  * @brief  Download a file via serial port
  * @param  None
  * @retval None
  */
int32_t av=0;
void SerialDownload(void)
{
    uint8_t Number[10] = " ";       //文件的大小字符串
    int32_t Size = 0;

    SerialPutString("Waiting for the file to be sent ... (press 'a' to abort)\n\r");
    Size = Ymodem_Receive(&tab_1024[0]);   //开始接收文件,成功会返回文件的大小
    av=Size;
    //首先需要定义一个大小为1024字节的数组tab_1024[1024]用来暂存接收到升级数据,接着在 DownloadFirmware()它调用
    //delay_ms(1000);  //延时1s，让secureCRT有足够时间关闭ymodem对话，而不影响下面的信息打印
    if (Size > 0)                   //返回成功
    {
        SerialPutString("\n\n\r Programming Completed Successfully!\n\r--------------------------------\r\n Name: ");
        SerialPutString(FileName);        //显示文件名
        Int2Str(Number, Size);
        SerialPutString("\n\r Size: ");
        SerialPutString(Number);          //显示文件大小
        SerialPutString(" Bytes\r\n");
        SerialPutString("-------------------\n");
    }
    else if (Size == -1)            //固件的大小超出处理器的flash空间
    {
        SerialPutString("\n\n\rThe image size is higher than the allowed space memory!\n\r");
    }
    else if (Size == -2)     //程序烧写不成功
    {
        SerialPutString("\n\n\rVerification failed!\n\r");
    }
    else if (Size == -3)      //用户终止
    {
        SerialPutString("\r\n\nAborted by user.\n\r");
    }
    else                    //其他错误
    {
        SerialPutString("\n\rFailed to receive the file!\n\r");
    }
}

/**
  * @brief  Upload a file via serial port.
  * @param  None
  * @retval None    将STM32内部的升级代码传送给上位机
  */
void SerialUpload(void)
{
    uint8_t status = 0 ; 

    SerialPutString("\n\n\rSelect Receive File\n\r");
    //判断等待接收到字符'C',在《YModem协议简介》中曾经提过，接收端会最先发送一个字符'C'向发送端寻求数据，
    //所以当开始上传时，需要等到接收到这个字符'C',如果在这期间，收到用户的按键输入，则终止传输。
    if (GetKey() == CRC16)       //收到字符'C'，便是ymodem询问数据
    {
        /* Transmit the flash image through ymodem protocol */
        status = Ymodem_Transmit((uint8_t*)APPLICATION_ADDRESS, (const uint8_t*)"UploadedFlashImage.bin", USER_FLASH_SIZE);

        if (status != 0)        //接收错误
        {
            SerialPutString("\n\rError Occurred while Transmitting File\n\r");
        }
        else               //接收正确
        {  
            SerialPutString("\n\rFile uploaded successfully \n\r");
        }
    }
    else           //终止接收
    {
        SerialPutString("\r\nAbort by user!\r\n");
    }
}

/**
  * @brief  在超级终端上显示主菜单
  * @param  None
  * @retval None
  */
void Main_Menu(void)
{
    uint8_t key = 0;

    SerialPutString("\r\n======================================================================");
    SerialPutString("\r\n=              (C) COPYRIGHT 2011 STMicroelectronics                 =");
    SerialPutString("\r\n=                                                                    =");
    SerialPutString("\r\n=  STM32F4xx In-Application Programming Application  (Version 1.0.0) =");
    SerialPutString("\r\n=                                                                    =");
    SerialPutString("\r\n=                                   By MCD Application Team          =");
    SerialPutString("\r\n======================================================================");
    SerialPutString("\r\n\r\n");

    //测试将加载用户应用程序的FLASH任何扇区是否有写保护
    if (FLASH_If_GetWriteProtectionStatus() == 0)   FlashProtection = 1;
    else                                            FlashProtection = 0;

    while (1)
    {
        SerialPutString("\r\n================== Main Menu ============================\r\n\n");
        SerialPutString("  Download Image To the STM32F4xx Internal Flash ------- 1\r\n\n");
        SerialPutString("  Upload Image From the STM32F4xx Internal Flash ------- 2\r\n\n");
        SerialPutString("  Execute The New Program ------------------------------ 3\r\n\n"); //执行新程序

        if(FlashProtection != 0)   //如果有写保护
        {
            SerialPutString("  Disable the write protection ------------------------- 4\r\n\n");
        }

        SerialPutString("==========================================================\r\n\n");


        key = GetKey();   //while一直等待接收到的按键指令

        //0x31就是这个字符的ASC码了，0x31是十六进制，转化成十进制是49，查ASC码表，49是字符‘1’。
        if (key == 0x31)  //从APP跳到Bootloader用的是字符'1',而官方也是字符'1'才进行升级	                         
        {
            SerialDownload();          //通过BootLoader更新app
        }
        else if (key == 0x32)
        {
            SerialUpload();            //从Flash读取内置的APP程序，生成bin文件
        }
        else if (key == 0x33)          //执行app程序
        {
            JumpAddress = *(__IO uint32_t*) (APPLICATION_ADDRESS + 4); //app代码区第2个字为程序开始地址
            Jump_To_Application = (pFunction) JumpAddress;     //函数指针赋值
            __set_MSP(*(__IO uint32_t*) APPLICATION_ADDRESS);  //初始化app堆栈地址
            Jump_To_Application();                             //调用虚拟函数
        }
        else if ((key == 0x34) && (FlashProtection == 1))  //写保护了并且键盘输入“4”
        {
            /* Disable the write protection */
            switch (FLASH_If_DisableWriteProtection())
            {
                case 1:
                    {
                        SerialPutString("Write Protection disabled...\r\n");
                        FlashProtection = 0;
                        break;
                    }
                case 2:
                    {
                        SerialPutString("Error: Flash write unprotection failed...\r\n");
                        break;
                    }
                default:
                    {
                    }
            }
        }
        else
        {
            if(FlashProtection==0)
            {
                SerialPutString("Invalid Number ! ==> The number should be either 1, 2 or 3\r");
            }
            else
            {
                SerialPutString("Invalid Number ! ==> The number should be either 1, 2, 3 or 4\r");
            }
        }
    }
}

/**
  * @}
  */

/*******************(C)COPYRIGHT 2011 STMicroelectronics *****END OF FILE******/
