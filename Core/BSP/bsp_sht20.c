/**
 ******************************************************************************
 * @file   bsp_sht20.c
 * @brief  温湿度传感器SHT20驱动
 *
 ******************************************************************************
 */
#include "bsp_sht20.h"
#include "i2c.h"
#include "stdio.h"

volatile SHT20_TemRH_Val gTemRH_Val; // 存储温湿度值

/*
**********************************************************************
* @fun     :BSP_SHT20_Read
* @brief   :根据指令读取sht20内部的寄存器
* @param   :
* @return  :sht20_reg_val
**********************************************************************
*/
uint16_t BSP_SHT20_Read(uint8_t sht20_cmd)
{
    uint16_t sht20_reg_val = 0;
    uint8_t sht20_reg_buff[2] = {0x00, 0x00};
    uint8_t retry = 5; // 重试3次

    while (retry--)
    {
        if (HAL_I2C_Mem_Read(&hi2c1, SHT20_ADDR_WRITE, sht20_cmd, 1, sht20_reg_buff, 2, 1000) == HAL_OK)
        {
            sht20_reg_buff[1] &= 0xFC;
            sht20_reg_val = (sht20_reg_buff[0] << 8) | sht20_reg_buff[1];
            return sht20_reg_val;
        }
        osDelay(10); // 重试前短暂延时
    }

    printf("SHT20 I2C读取失败\r\n");
    return 0;
}
/*
**********************************************************************
* @fun     :BSP_SHT20_GetData
* @brief   :获取sht20的温湿度数据
* @param   :
* @return  :none
**********************************************************************
*/
void BSP_SHT20_GetData(void)
{
	uint16_t pTem = 0, pHum = 0;
	// 读取数据
	pTem = BSP_SHT20_Read(SHT20_HOLD_M_READ_T);
	pHum = BSP_SHT20_Read(SHT20_HOLD_M_READ_RH);
	// 数据转换
	gTemRH_Val.Tem = -46.85f + 175.72f * ((float)pTem / 65536);
	gTemRH_Val.Hum = -6 + 125 * ((float)pHum / 65536);
	// printf("temperature:%.2f, humidity:%.2f\n", gTemRH_Val.Tem, gTemRH_Val.Hum);
}
/**
 * @brief  读取SHT20温度值（公式化写法，同芯片温度打印格式）
 * @retval 实际温度值（℃）
 */
float BSP_SHT20_GetT(void)
{
    // 直接一行完成：读取原始值 + 公式转换（无中间变量）
    return -46.85f + 175.72f * ((float)BSP_SHT20_Read(SHT20_HOLD_M_READ_T) / 65536);
}

/**
 * @brief  读取SHT20湿度值（公式化写法，同芯片温度打印格式）
 * @retval 实际湿度值（%RH）
 */
float BSP_SHT20_GetH(void)
{
    // 直接一行完成：读取原始值 + 公式转换（无中间变量）
    return -6.0f + 125.0f * ((float)BSP_SHT20_Read(SHT20_HOLD_M_READ_RH) / 65536);
}

/*
**********************************************************************
* @fun     :BSP_SHT20_GetData 
* @brief   :获取sht20的温湿度数据 freertos队列用
* @param   :
* @return  :none
**********************************************************************
*/
SHT20_TemRH_Val BSP_SHT20_GetData_Queue(void)
{
	uint16_t  pTem=0,pHum=0;
	//读取数据
	pTem=BSP_SHT20_Read(SHT20_HOLD_M_READ_T);
	pHum=BSP_SHT20_Read(SHT20_HOLD_M_READ_RH);
	//数据转换
	gTemRH_Val.Tem	= -46.85f+175.72f*((float)pTem/65536);
	gTemRH_Val.Hum  = -6+125*((float)pHum/65536);
	return gTemRH_Val;
}

// 在 bsp_sht20.c 中添加
void BSP_SHT20_Init(void)
{
    uint8_t reset_cmd = 0xFE; // SHT20复位指令
    // 发送复位指令，初始化传感器
    HAL_I2C_Master_Transmit(&hi2c1, SHT20_ADDR_WRITE, &reset_cmd, 1, 1000);
    osDelay(100); // 等待传感器稳定
}