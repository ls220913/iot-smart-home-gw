#include "nixietube.h"


// 定义一个保存了所有数字显示状态的数组
const uint8_t number[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f}; // 数字显示

// 定义一个用于保存想要显示的数字的变量
volatile uint16_t show_number = 0x1234; // 使用volatile使变量不被优化，每次都刷新读取

// 数码管显示函数
void led_dispaly()
{
	uint8_t which_where_data[2] = {0x00, 0x00}; // 创建一个用于保存段选与位选的数组

	// 使用switch进行判断，由于一次只能点亮一个，需要引入一个变量进行自增，循环对应各数码管
	static uint8_t choose = 0; // 用于位循环

	switch (choose)
	{
	case 0:
		which_where_data[0] = 0x10;							// 1-4位顺序为 0x02	0x04	0x08	0x10
		which_where_data[1] = number[show_number & 0x000F]; // 将想要显示的数字与之相&，就相当于盖上了其他位

		// SPI传输函数，参数为使用的SPI通道、要传输的数据、数据长度、超时时间
		HAL_SPI_Transmit(&hspi2, which_where_data, 2, 10);

		// 进行锁存操作，等效于写入一高一低电平
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);

		choose++; // 移动至下一位
		break;
	case 1:
		which_where_data[0] = 0x08;								 // 1-4位顺序为 0x02	0x04	0x08	0x10
		which_where_data[1] = number[show_number >> 4 & 0x000F]; // >>4	取第三位

		// SPI传输函数，参数为使用的SPI通道、要传输的数据、数据长度、超时时间
		HAL_SPI_Transmit(&hspi2, which_where_data, 2, 10);

		// 进行锁存操作，等效于写入一高一低电平
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);

		choose++; // 移动至下一位
		break;
	case 2:
		which_where_data[0] = 0x04; // 1-4位顺序为 0x02	0x04	0x08	0x10
		which_where_data[1] = number[show_number >> 8 & 0x000F];

		// SPI传输函数，参数为使用的SPI通道、要传输的数据、数据长度、超时时间
		HAL_SPI_Transmit(&hspi2, which_where_data, 2, 10);

		// 进行锁存操作，等效于写入一高一低电平
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);

		choose++; // 移动至下一位
		break;
	case 3:
		which_where_data[0] = 0x02; // 1-4位顺序为 0x02	0x04	0x08	0x10
		which_where_data[1] = number[show_number >> 12 & 0x000F];

		// SPI传输函数，参数为使用的SPI通道、要传输的数据、数据长度、超时时间
		HAL_SPI_Transmit(&hspi2, which_where_data, 2, 10);

		// 进行锁存操作，等效于写入一高一低电平
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);

		choose = 0; // 移动循环
		break;
	}
}

/***************************************下面只是换了个名字，功能一样的********************************************/
// 四位数码管显示函数
const uint8_t DisitTable[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f}; // 数字显示

volatile uint16_t gNixieShowData = 0x1234;

void update_nixiedisplay()
{
	uint8_t pDig4data[2] = {0x00, 0x00};
	static uint8_t pDis4CS = 0;

	switch (pDis4CS)
	{
	case 0:
		pDig4data[0] = 0x10;
		pDig4data[1] = DisitTable[gNixieShowData & 0x000F];
		HAL_SPI_Transmit(&hspi2, pDig4data, 2, 10);

		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);
		pDis4CS++;
		break;
	case 1:
		pDig4data[0] = 0x08;
		pDig4data[1] = DisitTable[gNixieShowData >> 4 & 0x000F];
		HAL_SPI_Transmit(&hspi2, pDig4data, 2, 10);

		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);

		pDis4CS++;
		break;
	case 2:
		pDig4data[0] = 0x04;
		pDig4data[1] = DisitTable[gNixieShowData >> 8 & 0x000F];
		HAL_SPI_Transmit(&hspi2, pDig4data, 2, 10);

		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);
		pDis4CS++;
		break;
	case 3:
		pDig4data[0] = 0x02;
		pDig4data[1] = DisitTable[gNixieShowData >> 12 & 0x000F];
		HAL_SPI_Transmit(&hspi2, pDig4data, 2, 10);

		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);
		pDis4CS = 0;
		break;
	}
}
