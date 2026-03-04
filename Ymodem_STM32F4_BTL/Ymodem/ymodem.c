/**
  ******************************************************************************
  * @file    STM32F4xx_IAP/src/ymodem.c 
  * @author  MCD Application Team
  * @version V1.0.0
  * @date    10-October-2011
  * @brief   This file provides all the software functions related to the ymodem 
  *          protocol.
  ******************************************************************************
  * @attention
  *
  * THE PRESENT FIRMWARE WHICH IS FOR GUIDANCE ONLY AIMS AT PROVIDING CUSTOMERS
  * WITH CODING INFORMATION REGARDING THEIR PRODUCTS IN ORDER FOR THEM TO SAVE
  * TIME. AS A RESULT, STMICROELECTRONICS SHALL NOT BE HELD LIABLE FOR ANY
  * DIRECT, INDIRECT OR CONSEQUENTIAL DAMAGES WITH RESPECT TO ANY CLAIMS ARISING
  * FROM THE CONTENT OF SUCH FIRMWARE AND/OR THE USE MADE BY CUSTOMERS OF THE
  * CODING INFORMATION CONTAINED HEREIN IN CONNECTION WITH THEIR PRODUCTS.
  *
  * <h2><center>&copy; COPYRIGHT 2011 STMicroelectronics</center></h2>
  ******************************************************************************
  */
/** @addtogroup STM32F4xx_IAP
  * @{
  */ 
  
/* Includes ------------------------------------------------------------------*/
#include "flash_if.h"
#include "common.h"
#include "ymodem.h"
#include "string.h"

extern uint8_t FileName[];


/**
  * @brief  Receive byte from sender          ymodem接收一个字节
  * @param  c: Character           c-存放接收到的字节 timeout-超时时间
  * @param  timeout: Timeout
  * @retval 0: Byte received
  *        -1: Timeout               
  */
static int32_t Receive_Byte (uint8_t *c, uint32_t timeout)
{
    while (timeout-- > 0)
    {
        if (SerialKeyPressed(c) == 1)   //如果收到串口数据
        {
            return 0;
        }
    }
    return -1;
}

/**
  * @brief  Send a byte    发送一个字节
  * @param  c: Character    c-要发送的字节
  * @retval 0: Byte sent
  */
static uint32_t Send_Byte (uint8_t c)
{
    SerialPutChar(c);
    return 0;
}

/**
  * @brief  Receive a packet from sender     接收一个数据包的函数
  * @param  data                             data-存放接收到的数据
  * @param  length                           length-数据包的长度
  * @param  timeout                          timeout-超时时间
  *     0: end of transmission               return : 0 -正常接收 -1 -接收错误
  *    -1: abort by sender
  *    >0: packet length
  * @retval 0: normally return
  *        -1: timeout or packet error
  *         1: abort by user
  */
static int32_t Receive_Packet (uint8_t *data, int32_t *length, uint32_t timeout)
{
    uint16_t i, packet_size;
    uint8_t c;
    *length = 0;
    if (Receive_Byte(&c, timeout) != 0)    //接收数据包的第一个字节
    {
        return -1;                         //Receive_Byte函数接收错误了，会返回-1，则条件成立。
    }
    switch (c)             //根据接收到的第一个字节进行判断
    {
        case SOH:                       //128字节数据包
            packet_size = PACKET_SIZE;  //记录数据包的长度
        break;
        
        case STX:                          //1024字节数据包
            packet_size = PACKET_1K_SIZE;  //记录数据包的长度
        break;
        
        case EOT:             //数据接收结束字符
            return 0;         //接收结束
        
        case CA:              //接收中止标志
            if ((Receive_Byte(&c, timeout) == 0) && (c == CA))    //等待接收中止字符
            {
                *length = -1;    //接收到中止字符
                return 0;
            }
            else           //接收超时
            {
                return -1;
            }
        
        case ABORT1:      //用户终止，用户按下'A'
        case ABORT2:      //用户终止，用户按下'a'
            return 1;     //接收终止
    
        default:      //接收错误
            return -1;
    }
    
    *data = c;        //保存第一个字节
    for (i = 1; i < (packet_size + PACKET_OVERHEAD); i ++)    //接收剩下的数据
    {
        if (Receive_Byte(data + i, timeout) != 0)
        {
            return -1;          //Receive_Byte函数接收错误了，会返回-1，则条件成立。
        }
    }
    
    //检测序号补码是是否正确
    if (data[PACKET_SEQNO_INDEX] != ((data[PACKET_SEQNO_COMP_INDEX] ^ 0xff) & 0xff))
    {
        return -1;               //接收错误
    }
    *length = packet_size;    //保存接收到的数据长度
    return 0;                 //正常接收
} 




/**
  * @brief  Receive a file using the ymodem protocol.            ymodem接收
  * @param  buf: Address of the first byte.                     buf-存放接收到的数据
  * @retval The size of the file.    0 -发送端传输中止 -1 -固件过大    -2 -flash烧写错误    -3 -用户终止
  */
int32_t Ymodem_Receive (uint8_t *buf)
{
    uint8_t packet_data[PACKET_1K_SIZE + PACKET_OVERHEAD], file_size[FILE_SIZE_LENGTH], *file_ptr, *buf_ptr;
    int32_t i, packet_length, session_done, file_done, packets_received, errors, session_begin, size = 0;
    uint32_t flashdestination, ramsource;

    flashdestination = APPLICATION_ADDRESS;
    //APP代码的起始地址,APPLICATION_ADDRESS=0x8004000,可在target界面根据情况设置。
    //这些都在ymodem.h里面的宏进行设置

    for(session_done = 0, errors = 0, session_begin = 0; ;)  //死循环，一个ymodem连接
    {
        for(packets_received = 0, file_done = 0, buf_ptr = buf; ;)   //死循环，不断接收数据
        {
            switch (Receive_Packet(packet_data, &packet_length, NAK_TIMEOUT))  //接收数据包
            {
                case 0:        //一包数据接收成功Receive_Packet返回值为0
                errors = 0;  
                switch (packet_length)
                {
                    case - 1:             //发送端中止传输
                        Send_Byte(ACK);   //回复
                        return 0;  
                    
                    case 0:               //接收结束或接收错误
                        Send_Byte(ACK);   //回复
                        file_done = 1;
                        break; 
                    
                    default:              //接收成功
                        if ((packet_data[PACKET_SEQNO_INDEX] & 0xff) != (packets_received & 0xff))
                        {                      
                            Send_Byte(NAK);  //接收错误的数据，回复NAK
                        }
                        else                 //接收到正确的数据
                        {
                            if (packets_received == 0)    //接收第一帧数据
                            {
                                if (packet_data[PACKET_HEADER] != 0)    //包含文件信息：文件名，文件长度等
                                {
                                    /* Filename packet has valid data */
                                    for (i = 0, file_ptr = packet_data + PACKET_HEADER; (*file_ptr != 0) && (i < FILE_NAME_LENGTH);)
                                    {
                                        FileName[i++] = *file_ptr++;   //保存文件名
                                    }
                                    FileName[i++] = '\0';             //文件名以'\0'结束
                                    for (i = 0, file_ptr ++; (*file_ptr != ' ') && (i < FILE_SIZE_LENGTH);)
                                    {
                                        file_size[i++] = *file_ptr++;   //文件大小
                                    }
                                    file_size[i++] = '\0';            //文件大小以'\0'结束
                                    Str2Int(file_size, &size);        //将文件大小字符串转换成整型

                                    /* Test the size of the image to be sent */
                                    /* Image size is greater than Flash size */
                                    if (size > (USER_FLASH_SIZE + 1))    //升级固件过大
                                    {
                                        /* End session */
                                        Send_Byte(CA);
                                        Send_Byte(CA);
                                        return -1;              //返回
                                    }
                                    /* erase user application area */
//                                    HAL_FLASH_Unlock();					//解锁，LR
                                    FLASH_If_Erase(APPLICATION_ADDRESS);  //擦除相应的flash空间
//                                    HAL_FLASH_Lock();                 //上锁,LR
                                    Send_Byte(CRC16);                 //发送'C',询问数据
                                }
                                /* Filename packet is empty, end session */
                                else           //文件名数据包为空，结束传输
                                {
                                    Send_Byte(ACK);
                                    file_done = 1;     //停止接收
                                    session_done = 1;  //结束对话
                                    break;
                                }
                            }
                            else    //文件信息保存完后开始接收数据
                            {
                                memcpy(buf_ptr, packet_data + PACKET_HEADER, packet_length);//拷贝数据 
                                ramsource = (uint32_t)buf;  //8位强制转化成32为数据

                                if (FLASH_If_Write(&flashdestination, (uint32_t*) ramsource, (uint16_t) packet_length/4)== 0) 
                                {         
                                    Send_Byte(ACK);    //flash烧写成功，回复ACK
                                }
                                else /* An error occurred while writing to Flash memory */
                                {
                                    /* End session */
                                    Send_Byte(CA);
                                    Send_Byte(CA);  //flash烧写错误，连续发送2次中止符CA
                                    return -2;      //烧写错误
                                }
                            }
                            packets_received ++;  //收到数据包的个数
                            session_begin = 1;    //设置接收中标志
                        }
                }
                break;
                    
                case 1:               //用户中止，Receive_Packet接收过程中，用户终止，返回值为1
                    Send_Byte(CA);    //连续发送2次中止符CA
                    Send_Byte(CA);
                    return -3;        //烧写中止
                
                default:              //检验错误
                    if (session_begin > 0)     //传输过程中发生错误
                    {
                        errors ++;
                    }
                    if (errors > MAX_ERRORS)   //错误超过上限
                    {
                        Send_Byte(CA);         //连续发送2次中止符CA
                        Send_Byte(CA);
                        return 0;              //传输过程发生过多错误
                    }
                    Send_Byte(CRC16);          //发送'C',继续接收
                break;
            }
        
            if (file_done != 0)       //文件接收完毕，退出循环
            {
                break;
            }
        }
        
        if (session_done != 0)      //对话结束，跳出循环
        {
            break;
        }
    }
    return (int32_t)size;    //返回接收到文件的大小
}






/**
  * @brief  check response using the ymodem protocol
  * @param  buf: Address of the first byte
  * @retval The size of the file
  */
int32_t Ymodem_CheckResponse(uint8_t c)
{
    return 0;
}







/**
  * @brief  Prepare the first block
  * @param  timeout
  *     0: end of transmission
  * @retval None
  */
void Ymodem_PrepareIntialPacket(uint8_t *data, const uint8_t* fileName, uint32_t *length)
{
  uint16_t i, j;
  uint8_t file_ptr[10];
  
  /* Make first three packet */
  data[0] = SOH;
  data[1] = 0x00;
  data[2] = 0xff;
  
  /* Filename packet has valid data */
  for (i = 0; (fileName[i] != '\0') && (i < FILE_NAME_LENGTH);i++)
  {
     data[i + PACKET_HEADER] = fileName[i];
  }

  data[i + PACKET_HEADER] = 0x00;
  
  Int2Str (file_ptr, *length);
  for (j =0, i = i + PACKET_HEADER + 1; file_ptr[j] != '\0' ; )
  {
     data[i++] = file_ptr[j++];
  }
  
  for (j = i; j < PACKET_SIZE + PACKET_HEADER; j++)
  {
    data[j] = 0;
  }
}






/**
  * @brief  Prepare the data packet
  * @param  timeout
  *     0: end of transmission
  * @retval None
  */
void Ymodem_PreparePacket(uint8_t *SourceBuf, uint8_t *data, uint8_t pktNo, uint32_t sizeBlk)
{
  uint16_t i, size, packetSize;
  uint8_t* file_ptr;
  
  /* Make first three packet */
  packetSize = sizeBlk >= PACKET_1K_SIZE ? PACKET_1K_SIZE : PACKET_SIZE;
  size = sizeBlk < packetSize ? sizeBlk :packetSize;
  if (packetSize == PACKET_1K_SIZE)
  {
     data[0] = STX;
  }
  else
  {
     data[0] = SOH;
  }
  data[1] = pktNo;
  data[2] = (~pktNo);
  file_ptr = SourceBuf;
  
  /* Filename packet has valid data */
  for (i = PACKET_HEADER; i < size + PACKET_HEADER;i++)
  {
     data[i] = *file_ptr++;
  }
  if ( size  <= packetSize)
  {
    for (i = size + PACKET_HEADER; i < packetSize + PACKET_HEADER; i++)
    {
      data[i] = 0x1A; /* EOF (0x1A) or 0x00 */
    }
  }
}





/**
  * @brief  Update CRC16 for input byte
  * @param  CRC input value 
  * @param  input byte
  * @retval None
  */
uint16_t UpdateCRC16(uint16_t crcIn, uint8_t byte)
{
  uint32_t crc = crcIn;
  uint32_t in = byte | 0x100;

  do
  {
    crc <<= 1;
    in <<= 1;
    if(in & 0x100)
      ++crc;
    if(crc & 0x10000)
      crc ^= 0x1021;
  }
  
  while(!(in & 0x10000));

  return crc & 0xffffu;
}






/**
  * @brief  Cal CRC16 for YModem Packet
  * @param  data
  * @param  length
  * @retval None
  */
uint16_t Cal_CRC16(const uint8_t* data, uint32_t size)
{
  uint32_t crc = 0;
  const uint8_t* dataEnd = data+size;

  while(data < dataEnd)
    crc = UpdateCRC16(crc, *data++);
 
  crc = UpdateCRC16(crc, 0);
  crc = UpdateCRC16(crc, 0);

  return crc&0xffffu;
}





/**
  * @brief  Cal Check sum for YModem Packet
  * @param  data
  * @param  length
  * @retval None
  */
uint8_t CalChecksum(const uint8_t* data, uint32_t size)
{
  uint32_t sum = 0;
  const uint8_t* dataEnd = data+size;

  while(data < dataEnd )
    sum += *data++;

  return (sum & 0xffu);
}






/**
  * @brief  Transmit a data packet using the ymodem protocol
  * @param  data
  * @param  length
  * @retval None
  */
void Ymodem_SendPacket(uint8_t *data, uint16_t length)
{
  uint16_t i;
  i = 0;
  while (i < length)
  {
    Send_Byte(data[i]);
    i++;
  }
}





/**
  * @brief  Transmit a file using the ymodem protocol
  * @param  buf: Address of the first byte
  * @retval The size of the file
  */
uint8_t Ymodem_Transmit (uint8_t *buf, const uint8_t* sendFileName, uint32_t sizeFile)
{
  
  uint8_t packet_data[PACKET_1K_SIZE + PACKET_OVERHEAD];
  uint8_t filename[FILE_NAME_LENGTH];
  uint8_t *buf_ptr, tempCheckSum;
  uint16_t tempCRC;
  uint16_t blkNumber;
  uint8_t receivedC[2], CRC16_F = 0, i;
  uint32_t errors, ackReceived, size = 0, pktSize;

  errors = 0;
  ackReceived = 0;
  for (i = 0; i < (FILE_NAME_LENGTH - 1); i++)
  {
    filename[i] = sendFileName[i];
  }
  CRC16_F = 1;
    
  /* Prepare first block */
  Ymodem_PrepareIntialPacket(&packet_data[0], filename, &sizeFile);
  
  do 
  {
    /* Send Packet */
    Ymodem_SendPacket(packet_data, PACKET_SIZE + PACKET_HEADER);

    /* Send CRC or Check Sum based on CRC16_F */
    if (CRC16_F)
    {
       tempCRC = Cal_CRC16(&packet_data[3], PACKET_SIZE);
       Send_Byte(tempCRC >> 8);
       Send_Byte(tempCRC & 0xFF);
    }
    else
    {
       tempCheckSum = CalChecksum (&packet_data[3], PACKET_SIZE);
       Send_Byte(tempCheckSum);
    }
  
    /* Wait for Ack and 'C' */
    if (Receive_Byte(&receivedC[0], 10000) == 0)  
    {
      if (receivedC[0] == ACK)
      { 
        /* Packet transferred correctly */
        ackReceived = 1;
      }
    }
    else
    {
        errors++;
    }
  }while (!ackReceived && (errors < 0x0A));    //校验错误重发
  
  if (errors >=  0x0A)
  {
    return errors;
  }
  buf_ptr = buf;
  size = sizeFile;
  blkNumber = 0x01;
  /* Here 1024 bytes package is used to send the packets */
  
  
  /* Resend packet if NAK  for a count of 10 else end of communication */
  while (size)
  {
    /* Prepare next packet */
    Ymodem_PreparePacket(buf_ptr, &packet_data[0], blkNumber, size);
    ackReceived = 0;
    receivedC[0]= 0;
    errors = 0;
    do
    {
      /* Send next packet */
      if (size >= PACKET_1K_SIZE)
      {
        pktSize = PACKET_1K_SIZE;
       
      }
      else
      {
        pktSize = PACKET_SIZE;
      }
      Ymodem_SendPacket(packet_data, pktSize + PACKET_HEADER);
      /* Send CRC or Check Sum based on CRC16_F */
      /* Send CRC or Check Sum based on CRC16_F */
      if (CRC16_F)
      {
         tempCRC = Cal_CRC16(&packet_data[3], pktSize);
         Send_Byte(tempCRC >> 8);
         Send_Byte(tempCRC & 0xFF);
      }
      else
      {
        tempCheckSum = CalChecksum (&packet_data[3], pktSize);
        Send_Byte(tempCheckSum);
      }
      
      /* Wait for Ack */
      if ((Receive_Byte(&receivedC[0], 100000) == 0)  && (receivedC[0] == ACK))
      {
        ackReceived = 1;  
        if (size > pktSize)
        {
           buf_ptr += pktSize;  
           size -= pktSize;
           if (blkNumber == (USER_FLASH_SIZE/1024))
           {
             return 0xFF; /*  error */
           }
           else
           {
              blkNumber++;
           }
        }
        else
        {
          buf_ptr += pktSize;
          size = 0;
        }
      }
      else
      {
        errors++;
      }
    }while(!ackReceived && (errors < 0x0A));
    /* Resend packet if NAK  for a count of 10 else end of communication */
    
    if (errors >=  0x0A)
    {
      return errors;
    }
    
  }
  ackReceived = 0;
  receivedC[0] = 0x00;
  errors = 0;
  do 
  {
    Send_Byte(EOT);
    /* Send (EOT); */
    /* Wait for Ack */
    if ((Receive_Byte(&receivedC[0], 10000) == 0)  && receivedC[0] == ACK)
    {
      ackReceived = 1;  
    }
    else
    {
      errors++;
    }
  }while (!ackReceived && (errors < 0x0A));
    
  if (errors >=  0x0A)
  {
    return errors;
  }
  
  /* Last packet preparation */
  ackReceived = 0;
  receivedC[0] = 0x00;
  errors = 0;

  packet_data[0] = SOH;
  packet_data[1] = 0;
  packet_data [2] = 0xFF;

  for (i = PACKET_HEADER; i < (PACKET_SIZE + PACKET_HEADER); i++)
  {
     packet_data [i] = 0x00;
  }
  
  do 
  {
    /* Send Packet */
    Ymodem_SendPacket(packet_data, PACKET_SIZE + PACKET_HEADER);

    /* Send CRC or Check Sum based on CRC16_F */
    tempCRC = Cal_CRC16(&packet_data[3], PACKET_SIZE);
    Send_Byte(tempCRC >> 8);
    Send_Byte(tempCRC & 0xFF);
  
    /* Wait for Ack and 'C' */
    if (Receive_Byte(&receivedC[0], 10000) == 0)  
    {
      if (receivedC[0] == ACK)
      { 
        /* Packet transferred correctly */
        ackReceived = 1;
      }
    }
    else
    {
        errors++;
    }
  }while (!ackReceived && (errors < 0x0A));

  /* Resend packet if NAK  for a count of 10  else end of communication */
  if (errors >=  0x0A)
  {
    return errors;
  }  
  
  do 
  {
    Send_Byte(EOT);
    /* Send (EOT); */
    /* Wait for Ack */
    if ((Receive_Byte(&receivedC[0], 10000) == 0)  && receivedC[0] == ACK)
    {
      ackReceived = 1;  
    }
    else
    {
      errors++;
    }
  }while (!ackReceived && (errors < 0x0A));

  if (errors >=  0x0A)
  {
    return errors;
  }
  return 0; /* file transmitted successfully */
}

/**
  * @}
  */

/*******************(C)COPYRIGHT 2011 STMicroelectronics *****END OF FILE****/

