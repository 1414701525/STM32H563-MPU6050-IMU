#include <stdint.h>
#include "IMU_HAL.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../Drivers/imu/mpu6050/inc/MPU6050_reg.h"

#include "../../Drivers/STM32H5xx_HAL_Driver/Inc/stm32h5xx_hal.h"

#ifdef HAL_I2C_MODULE_ENABLED
#include "../../Drivers/STM32H5xx_HAL_Driver/Inc/stm32h5xx_hal_i2c.h"
#endif

#ifdef HAL_SPI_MODULE_ENABLED
#include "../../Drivers/STM32H5xx_HAL_Driver/Inc/stm32h5xx_hal_spi.h"
#endif

#define PI 3.1415926
#define G 9.8

/**
 * @brief 将原始ADC数据转换为物理量
 * @param imu_instance IMU实例指针
 * @param orin_imu_data 原始数据指针
 * @param out_imu_data 输出物理量数据指针
 * @retval IMU_OK成功, IMU_ERROR失败
 */
IMU_StatusTypeDef IMU_EX_AccGyroData_Default(const IMU_Instance_t *imu_instance, const IMU_DData_t *orin_imu_data, IMU_AData_t *out_imu_data)
{
    /* 缓存的缩放因子 */
    static float acc_scale_factor = 0.0f;
    static float gyro_scale_factor = 0.0f;
    static uint8_t acc_bits = 0;
    static uint8_t gyro_bits = 0;

    /* 更新加速度缩放因子 */
    if (acc_bits != imu_instance->IMU_info->ACC_ADC_Bit)
    {
        acc_bits = imu_instance->IMU_info->ACC_ADC_Bit;
        acc_scale_factor = 2.0f * (float)imu_instance->IMU_info->acc_scale_max / (float)(1 << acc_bits);
    }

    /* 更新陀螺仪缩放因子 */
    if (gyro_bits != imu_instance->IMU_info->GYRO_ADC_Bit)
    {
        gyro_bits = imu_instance->IMU_info->GYRO_ADC_Bit;
        gyro_scale_factor = 2.0f * (float)imu_instance->IMU_info->gyro_scale_max / (float)(1 << gyro_bits);
    }

    /* 转换加速度数据 */
    out_imu_data->acc_x = acc_scale_factor * orin_imu_data->out_data.acc_x;
    out_imu_data->acc_y = acc_scale_factor * orin_imu_data->out_data.acc_y;
    out_imu_data->acc_z = acc_scale_factor * orin_imu_data->out_data.acc_z;

    /* 转换陀螺仪数据 */
    out_imu_data->gyro_x = gyro_scale_factor * orin_imu_data->out_data.gyro_x;
    out_imu_data->gyro_y = gyro_scale_factor * orin_imu_data->out_data.gyro_y;
    out_imu_data->gyro_z = gyro_scale_factor * orin_imu_data->out_data.gyro_z;

    return IMU_OK;
}

/**
 * @brief 默认写寄存器函数
 * @param imu_instance IMU实例指针
 * @param reg 寄存器地址
 * @param pdata 数据指针
 * @param data_len 数据长度
 * @retval IMU_OK成功, IMU_ERROR失败
 */
IMU_StatusTypeDef IMU_Write_Default(const IMU_Instance_t *imu_instance, uint8_t reg, uint8_t *pdata, uint16_t data_len)
{
    switch (imu_instance->imu_trans_mode)
    {
    case TRANSFER_MODE_POLLING:
        switch (imu_instance->imu_CommInterface)
        {
#ifdef HAL_I2C_MODULE_ENABLED
        case COMM_INTERFACE_HWI2C:
        {
            const HAL_StatusTypeDef IIC_Write_res = HAL_I2C_Mem_Write(imu_instance->IMU_transport_pointer,
                                                                      imu_instance->IMU_info->slaveid_8bit << 1, /* 7位地址左移1位 */
                                                                      reg,
                                                                      I2C_MEMADD_SIZE_8BIT,
                                                                      pdata,
                                                                      data_len,
                                                                      100);
            if (IIC_Write_res != HAL_OK)
            {
                printf("IMU IIC Write Addr = 0x%x Data = 0x%x Fail ", reg, *pdata);
                if (IIC_Write_res == HAL_ERROR)
                    printf("IIC Res status = %s  \r\n", "HAL_ERROR");
                else if (IIC_Write_res == HAL_BUSY)
                    printf("IIC Res status = %s \r\n", "HAL_BUSY");
                return IMU_ERROR;
            }
            break;
        }
#endif

        case COMM_INTERFACE_SoftI2C:
            if (imu_instance->imu_ex_funtions->IMU_EX_Write_OneByte != NULL)
                imu_instance->imu_ex_funtions->IMU_EX_Write_OneByte(imu_instance->IMU_info->slaveid_8bit, reg, pdata, data_len);
            else
            {
                printf("IMU instance has not set EXIICWrite pointer\r\n");
                return IMU_ERROR;
            }
            break;

#ifdef HAL_SPI_MODULE_ENABLED
        case COMM_INTERFACE_HWSPI:
        {
            HAL_StatusTypeDef spi_status;
            spi_status = HAL_SPI_Transmit((SPI_HandleTypeDef *)imu_instance->IMU_transport_pointer,
                                          &reg,
                                          data_len,
                                          100);
            if (spi_status != HAL_OK)
            {
                return IMU_ERROR;
            }

            spi_status = HAL_SPI_Transmit((SPI_HandleTypeDef *)imu_instance->IMU_transport_pointer,
                                          pdata,
                                          data_len,
                                          200);
            if (spi_status != HAL_OK)
            {
                return IMU_ERROR;
            }
            break;
        }
#endif

        default:
            break;
        }
        break;

    default:
        break;
    }

    return IMU_OK;
}

/**
 * @brief 默认读寄存器函数
 * @param imu_instance IMU实例指针
 * @param reg 寄存器地址
 * @param pdata 数据指针
 * @param data_len 数据长度
 * @retval IMU_OK成功, IMU_ERROR失败
 */
IMU_StatusTypeDef IMU_Read_Default(const IMU_Instance_t *imu_instance, uint8_t reg, uint8_t *pdata, uint16_t data_len)
{
    switch (imu_instance->imu_trans_mode)
    {
    case TRANSFER_MODE_POLLING:
        switch (imu_instance->imu_CommInterface)
        {
#ifdef HAL_I2C_MODULE_ENABLED
        case COMM_INTERFACE_HWI2C:
        {
            const HAL_StatusTypeDef IIC_Read_res = HAL_I2C_Mem_Read(imu_instance->IMU_transport_pointer,
                                                                    imu_instance->IMU_info->slaveid_8bit << 1, /* 7位地址左移1位 */
                                                                    reg,
                                                                    I2C_MEMADD_SIZE_8BIT,
                                                                    pdata,
                                                                    data_len,
                                                                    200);
            if (IIC_Read_res != HAL_OK)
            {
                printf("IMU IIC Read Addr = 0x%x Fail", reg);
                if (IIC_Read_res == HAL_ERROR)
                    printf("IIC Res status = %s  \r\n", "HAL_ERROR");
                else if (IIC_Read_res == HAL_BUSY)
                    printf("IIC Res status = %s \r\n", "HAL_BUSY");
                return IMU_ERROR;
            }
            break;
        }
#endif

        case COMM_INTERFACE_SoftI2C:
            if (imu_instance->imu_ex_funtions->IMU_EX_Read_OneByte != NULL)
            {
                imu_instance->imu_ex_funtions->IMU_EX_Read_OneByte(imu_instance->IMU_info->slaveid_8bit, reg, pdata, data_len);
            }
            else
            {
                printf("NOT set soft iic fun pointer\r\n");
                return IMU_ERROR;
            }
            break;

#ifdef HAL_SPI_MODULE_ENABLED
        case COMM_INTERFACE_HWSPI:
        {
            HAL_StatusTypeDef spi_status;
            spi_status = HAL_SPI_Receive((SPI_HandleTypeDef *)imu_instance->IMU_transport_pointer,
                                         &reg,
                                         data_len,
                                         100);
            if (spi_status != HAL_OK)
            {
                return IMU_ERROR;
            }

            spi_status = HAL_SPI_Receive((SPI_HandleTypeDef *)imu_instance->IMU_transport_pointer,
                                         pdata,
                                         data_len,
                                         200);
            if (spi_status != HAL_OK)
            {
                return IMU_ERROR;
            }
            break;
        }
#endif

        default:
            break;
        }
    default:
        break;
    }

    return IMU_OK;
}

/**
 * @brief 执行IMU寄存器配置序列
 * @param imu_instance IMU实例指针
 * @param imu_config 配置序列指针
 * @param cnt 配置项数量
 * @retval IMU_OK成功, IMU_ERROR失败
 */
IMU_StatusTypeDef IMU_initIMUCfg_Default(const IMU_Instance_t *imu_instance, const IMU_RegCfg *imu_config, uint16_t cnt)
{
    const IMU_RegCfg *config_ptr = imu_config;
    IMU_StatusTypeDef status = IMU_OK;
    for (int i = 0; i < cnt; i++)
    {
        if (config_ptr->W_R == IMU_OP_WRITE)
        {
            status = imu_instance->IMU_Write(imu_instance, config_ptr->addr_8bit, (uint8_t *)&config_ptr->data_8bit, 1);
            if (status != IMU_OK)
            {
                printf("IMU Init Write Fail at step %d, addr = 0x%x\r\n", i, config_ptr->addr_8bit);
                return IMU_ERROR;
            }
            /* 检测复位命令(PWR_MGMT_1写入0x80)并插入延时 */
            if (config_ptr->addr_8bit == 0x6B && config_ptr->data_8bit == 0x80)
            {
                /* MPU6050复位后需要50-100ms才能响应I2C命令 */
                imu_instance->imu_ex_funtions->Delay_us(100000); /* 100ms */
            }
        }
        else if (config_ptr->W_R == IMU_OP_READ)
        {
            uint8_t tmp = 0;
            status = imu_instance->IMU_Read(imu_instance, config_ptr->addr_8bit, &tmp, 1);
            if (status != IMU_OK)
            {
                printf("IMU Init Read Fail at step %d, addr = 0x%x\r\n", i, config_ptr->addr_8bit);
                return IMU_ERROR;
            }
            if (config_ptr->addr_8bit == MPU6050_RA_WHO_AM_I)
            {
                if (config_ptr->data_8bit != tmp)
                {
                    printf("IMU WHO_AM_I mismatch: expected 0x%x, got 0x%x\r\n",
                           config_ptr->data_8bit,
                           tmp);
                    return IMU_ERROR;
                }
                printf("IMU Init Read Data and check OK : addr = 0x%x,data = 0x%x\r\n", config_ptr->addr_8bit, config_ptr->data_8bit);
            }
        }
        else if (config_ptr->W_R == IMU_OP_WRITEBit)
        {
            imu_instance->imu_ex_funtions->IMU_EX_WriteBit(imu_instance, config_ptr->addr_8bit, config_ptr->bit_offset, config_ptr->bit_length, config_ptr->bit_value);
        }
        else
            return IMU_ERROR;
        config_ptr++;
        imu_instance->imu_ex_funtions->Delay_us(1000);
    }
    return IMU_OK;
}

/**
 * @brief 初始化IMU实例的默认函数指针
 * @param imu_instance IMU实例指针
 * @retval IMU_OK成功, IMU_ERROR失败
 */
IMU_StatusTypeDef IMU_Init_DefaultFunction(IMU_Instance_t *imu_instance)
{
    imu_instance->IMU_EX_AccGyroData = IMU_EX_AccGyroData_Default;
    if ((imu_instance->IMU_EX_AccGyroData == NULL))
    {
        printf("IMU Init IMU_EX_AccGyroData Fun Error\r\n");
        return IMU_ERROR;
    }

    imu_instance->IMU_Init_IMUCfg = IMU_initIMUCfg_Default;
    if ((imu_instance->IMU_Init_IMUCfg == NULL))
    {
        printf("IMU Init IMU_Init_IMUCfg Fun Error\r\n");
        return IMU_ERROR;
    }
    imu_instance->IMU_Read = IMU_Read_Default;
    if ((imu_instance->IMU_Read == NULL))
    {
        printf("IMU Init IMU_Read Fun Error\r\n");
        return IMU_ERROR;
    }
    imu_instance->IMU_Write = IMU_Write_Default;
    if ((imu_instance->IMU_Write == NULL))
    {
        printf("IMU Init IMU_Write Fun Error\r\n");
        return IMU_ERROR;
    }
    imu_instance->imu_ex_funtions->u8_ex_u16 = u8_ex_u16_default;
    if ((imu_instance->imu_ex_funtions->u8_ex_u16 == NULL))
    {
        printf("IMU Init u8_ex_u16 Fun Error\r\n");
        return IMU_ERROR;
    }
    imu_instance->imu_ex_funtions->IMU_EX_WriteBit = IMU_RegSetBit;
    if ((imu_instance->imu_ex_funtions->IMU_EX_WriteBit == NULL))
    {
        printf("IMU Init IMU_EX_WriteBit Fun Error\r\n");
        return IMU_ERROR;
    }
    imu_instance->IMU_EX_GetCfgFun = IMU_EX_GetCfgFun_Default;
    if ((imu_instance->IMU_EX_GetCfgFun == NULL))
    {
        printf("IMU Init IMU_EX_GetCfgFun Fun Error\r\n");
        return IMU_ERROR;
    }
    imu_instance->IMU_Get_GyroAccData = IMU_Get_GyroAccData_Default;
    if ((imu_instance->IMU_Get_GyroAccData == NULL))
    {
        printf("IMU Init IMU_Get_GyroAccData Fun Error\r\n");
        return IMU_ERROR;
    }
    imu_instance->imu_ex_funtions->Delay_us = delay_us_Defalut;
    if ((imu_instance->imu_ex_funtions->Delay_us == NULL))
    {
        printf("IMU Init imu_ex_funtions Delay_us Fun Error\r\n");
        return IMU_ERROR;
    }
    return IMU_OK;
}

/**
 * @brief 读取陀螺仪和加速度计原始数据
 * @param imu_instance IMU实例指针
 * @param IMU_Reg_Seq 寄存器配置序列
 * @param RegCfgSeq_Len 配置序列长度
 * @param out_imu_data 输出数据指针
 * @retval IMU_OK成功, IMU_ERROR失败
 */
IMU_StatusTypeDef IMU_Get_GyroAccData_Default(const IMU_Instance_t *imu_instance, const IMU_RegCfg *IMU_Reg_Seq, uint16_t RegCfgSeq_Len, IMU_DData_t *out_imu_data)
{
    uint16_t tmp;

    /* I2C连续读取缓冲区 */
    uint8_t data_buffer[14]; /* 7个寄存器x2字节=14字节 */

    /* 从加速度X高位寄存器开始连续读取14字节 */
    IMU_StatusTypeDef status = imu_instance->IMU_Read(imu_instance, MPU6050_RA_ACCEL_XOUT_H, data_buffer, 14);
    if (status != IMU_OK)
    {
        return IMU_ERROR; /* I2C读取失败 */
    }

    /* 解析加速度数据 */
    tmp = (data_buffer[0] << 8) | data_buffer[1];
    out_imu_data->out_data.acc_x = (int16_t)tmp - out_imu_data->Base_data.acc_x;

    tmp = (data_buffer[2] << 8) | data_buffer[3];
    out_imu_data->out_data.acc_y = (int16_t)tmp - out_imu_data->Base_data.acc_y;

    tmp = (data_buffer[4] << 8) | data_buffer[5];
    out_imu_data->out_data.acc_z = (int16_t)tmp - out_imu_data->Base_data.acc_z;

    /* 解析温度数据 */
    tmp = (data_buffer[6] << 8) | data_buffer[7];
    out_imu_data->out_data.temp = (int16_t)tmp - out_imu_data->Base_data.temp;

    /* 解析陀螺仪数据 */
    tmp = (data_buffer[8] << 8) | data_buffer[9];
    out_imu_data->out_data.gyro_x = (int16_t)tmp - out_imu_data->Base_data.gyro_x;

    tmp = (data_buffer[10] << 8) | data_buffer[11];
    out_imu_data->out_data.gyro_y = (int16_t)tmp - out_imu_data->Base_data.gyro_y;

    tmp = (data_buffer[12] << 8) | data_buffer[13];
    out_imu_data->out_data.gyro_z = (int16_t)tmp - out_imu_data->Base_data.gyro_z;

    return IMU_OK;
}

/**
 * @brief 将两个uint8_t合并为uint16_t
 * @param Pdata 输入数据指针
 * @param out_u16data 输出数据指针
 * @param EndianType 字节序类型
 */
void u8_ex_u16_default(const uint8_t *Pdata, uint16_t *out_u16data, const IMU_Reg_EndianType EndianType)
{
    if (EndianType == IMU_Reg_BigEndian)
        (*out_u16data) = ((*Pdata) << 8) | (*(Pdata + 1));
    else if (EndianType == IMU_Reg_LittleEndian)
        (*out_u16data) = (*(Pdata + 1) << 8) | (*Pdata);
}

/**
 * @brief 设置寄存器指定位
 * @param imu_instance IMU实例指针
 * @param RegAddr 寄存器地址
 * @param BitStart 起始位
 * @param Length 位长度
 * @param Data 要写入的数据
 */
void IMU_RegSetBit(const IMU_Instance_t *imu_instance, uint8_t RegAddr, uint8_t BitStart, uint8_t Length, uint8_t Data)
{
    uint8_t Dat, Mask;
    if (imu_instance->IMU_Read(imu_instance, RegAddr, &Dat, 1) != IMU_OK)
    {
        return; /* 读取失败 */
    }
    Mask = (0xFF << (BitStart + 1)) | 0xFF >> ((8 - BitStart) + Length - 1);
    Data <<= (8 - Length);
    Data >>= (7 - BitStart);
    Dat &= Mask;
    Dat |= Data;
    imu_instance->IMU_Write(imu_instance, RegAddr, &Dat, 1);
}

/**
 * @brief 设置扩展配置获取函数
 * @param imu_instance IMU实例指针
 * @param in_outseq 配置序列输出指针
 * @param seq_len 序列长度输出指针
 * @param GetCfgFun 获取配置函数指针
 * @retval IMU_OK成功
 */
IMU_StatusTypeDef IMU_EX_GetCfgFun_Default(IMU_Instance_t *imu_instance, const IMU_RegCfg **in_outseq, uint16_t *seq_len, IMU_StatusTypeDef (*GetCfgFun)(const IMU_RegCfg **config_out, uint16_t *cnt))
{
    imu_instance->IMU_Get_RegCfg = GetCfgFun;
    imu_instance->IMU_Get_RegCfg(in_outseq, seq_len);
    return IMU_OK;
}

/**
 * @brief 默认延时函数, 基于SysTick
 * @param us 延时时间, 单位微秒
 */
void delay_us_Defalut(int us)
{
    /* 使用SysTick实现毫秒级延时 */
    int start = HAL_GetTick();
    int target = start + (us + 999) / 1000; /* 微秒转毫秒, 向上取整 */

    while (HAL_GetTick() < target)
    {
        /* 等待SysTick中断 */
    }
}

/**
 * @brief 初始化卡尔曼滤波器
 * @param Kalman 卡尔曼结构体指针
 * @param Q_angle 角度过程噪声协方差
 * @param Q_bias 零偏过程噪声协方差
 * @param R_measure 测量噪声协方差
 */
void Kalman_Init(Kalman_t *Kalman, double Q_angle, double Q_bias, double R_measure)
{
    Kalman->angle = 0.0;
    Kalman->bias = 0.0;
    Kalman->P[0][0] = 0.0;
    Kalman->P[0][1] = 0.0;
    Kalman->P[1][0] = 0.0;
    Kalman->P[1][1] = 0.0;
    Kalman->Q_angle = Q_angle;
    Kalman->Q_bias = Q_bias;
    Kalman->R_measure = R_measure;
}

/**
 * @brief 卡尔曼滤波器更新, 融合加速度计角度和陀螺仪角速度
 * @param Kalman 卡尔曼结构体指针
 * @param newAngle 加速度计计算的角度
 * @param newRate 陀螺仪角速度
 * @param dt 采样周期
 * @retval 滤波后的角度
 */
double Kalman_getAngle(Kalman_t *Kalman, double newAngle, double newRate, double dt)
{
    double rate = newRate - Kalman->bias; /* 减去估计的零偏 */
    Kalman->angle += dt * rate;           /* 角度积分: theta = theta + dt * (rate - bias) */

    /* 更新误差协方差矩阵P */
    Kalman->P[0][0] += dt * (dt * Kalman->P[1][1] - Kalman->P[0][1] - Kalman->P[1][0] + Kalman->Q_angle);
    Kalman->P[0][1] -= dt * Kalman->P[1][1];
    Kalman->P[1][0] -= dt * Kalman->P[1][1];
    Kalman->P[1][1] += Kalman->Q_bias * dt; /* 零偏过程噪声累积 */

    double S = Kalman->P[0][0] + Kalman->R_measure; /* 新息协方差: P+R */
    double K[2];
    K[0] = Kalman->P[0][0] / S; /* 卡尔曼增益K1 */
    K[1] = Kalman->P[1][0] / S; /* 卡尔曼增益K2 */

    double y = newAngle - Kalman->angle; /* 新息: z_k - H*x_k */
    Kalman->angle += K[0] * y;           /* 状态更新: x_k = x_k-1 + K[0] * y */
    Kalman->bias += K[1] * y;            /* 零偏更新: bias = bias + K[1] * y */

    double P00_temp = Kalman->P[0][0];
    double P01_temp = Kalman->P[0][1];

    /* 误差协方差更新: P = (I - K*H) * P */
    Kalman->P[0][0] -= K[0] * P00_temp;
    Kalman->P[0][1] -= K[0] * P01_temp;
    Kalman->P[1][0] -= K[1] * P00_temp;
    Kalman->P[1][1] -= K[1] * P01_temp;

    return Kalman->angle;
}

/**
 * @brief 计算姿态角, 融合加速度计和陀螺仪数据
 * @param imu_instance IMU实例指针
 * @param gyro_data 原始数据指针
 * @param angle_data 姿态数据指针
 * @param dt 采样周期
 * @param KalmanX X轴卡尔曼滤波器指针
 * @param KalmanY Y轴卡尔曼滤波器指针
 */
void IMU_Calculate_Angle(const IMU_Instance_t *imu_instance, IMU_DData_t *gyro_data, IMU_AData_t *angle_data, double dt, Kalman_t *KalmanX, Kalman_t *KalmanY)
{
    /* 从加速度计计算横滚角 */
    double roll_sqrt = sqrt(
        angle_data->acc_x * angle_data->acc_x + angle_data->acc_z * angle_data->acc_z);
    if (roll_sqrt != 0.0)
    {
        angle_data->roll = atan(angle_data->acc_y / roll_sqrt) * RAD_TO_DEG;
    }
    else
    {
        angle_data->roll = 0.0;
    }
    /* 从加速度计计算俯仰角 */
    angle_data->pitch = atan2(-angle_data->acc_x, angle_data->acc_z) * RAD_TO_DEG;

    /* 处理俯仰角过90度时的奇点问题 */
    if ((angle_data->pitch < -90 && angle_data->KalmanAngleY > 90) || (angle_data->pitch > 90 && angle_data->KalmanAngleY < -90))
    {
        KalmanY->angle = angle_data->pitch;
        angle_data->KalmanAngleY = angle_data->pitch;
    }
    else
    {
        angle_data->KalmanAngleY = Kalman_getAngle(KalmanY, angle_data->pitch, angle_data->gyro_y, dt);
    }
    /* 俯仰角超过90度时, X轴陀螺仪方向反转 */
    if (fabs(angle_data->KalmanAngleY) > 90)
        angle_data->gyro_x = -angle_data->gyro_x;
    angle_data->KalmanAngleX = Kalman_getAngle(KalmanX, angle_data->roll, angle_data->gyro_x, dt);
}

/**
 * @brief 初始化低通滤波器零偏估计模块
 * @param lpf 低通滤波器结构体指针
 * @param cutoff_freq 截止频率
 * @param sample_freq 采样频率
 */
void LPF_Bias_Init(LPF_Bias_t *lpf, double cutoff_freq, double sample_freq)
{
    /* 计算低通滤波器系数: alpha = dt / (tau + dt) */
    double tau = 1.0 / (2.0 * PI * cutoff_freq);
    double dt = 1.0 / sample_freq;
    lpf->alpha_x = dt / (tau + dt);
    lpf->alpha_y = dt / (tau + dt);
    lpf->alpha_z = dt / (tau + dt);

    /* 初始化固定零偏 */
    lpf->fixed_bias_x = 0.0;
    lpf->fixed_bias_y = 0.0;
    lpf->fixed_bias_z = 0.0;

    /* 初始化动态零偏 */
    lpf->bias_x = 0.0;
    lpf->bias_y = 0.0;
    lpf->bias_z = 0.0;
}

/**
 * @brief 更新低通滤波器零偏估计
 * @param lpf 低通滤波器结构体指针
 * @param gyro_x 陀螺仪X轴角速度
 * @param gyro_y 陀螺仪Y轴角速度
 * @param gyro_z 陀螺仪Z轴角速度
 */
void LPF_Bias_Update(LPF_Bias_t *lpf, double gyro_x, double gyro_y, double gyro_z)
{
    double gyro_mag = sqrt(gyro_x * gyro_x + gyro_y * gyro_y + gyro_z * gyro_z);
    double alpha = 0.0;

    /* 根据角速度模值自适应调整滤波系数 */
    if (gyro_mag > 10)
    {
        alpha = 0.00624; /* 快速运动: 低截止频率(~0.1Hz) */
    }
    else if (gyro_mag > 5)
    {
        alpha = 0.0591; /* 中速运动: 中等截止频率(~1Hz) */
    }
    else
    {
        alpha = 0.386; /* 静止: 高截止频率(~10Hz) */
    }

    lpf->alpha_x = alpha;
    lpf->alpha_y = alpha;
    lpf->alpha_z = alpha;

    /* 一阶低通滤波: y(n) = alpha * x(n) + (1 - alpha) * y(n-1) */
    lpf->bias_x = lpf->alpha_x * gyro_x + (1.0 - lpf->alpha_x) * lpf->bias_x;
    lpf->bias_y = lpf->alpha_y * gyro_y + (1.0 - lpf->alpha_y) * lpf->bias_y;
    lpf->bias_z = lpf->alpha_z * gyro_z + (1.0 - lpf->alpha_z) * lpf->bias_z;
}

/**
 * @brief 从陀螺仪角速度积分计算角度
 * @param angle_data 姿态数据指针
 * @param dt 采样周期
 */
void IMU_Calculate_Angle_From_Gyro(IMU_AData_t *angle_data, double dt)
{
    /* 梯形积分: angle = angle + (current_gyro + previous_gyro) * dt / 2 */
    angle_data->GyroAngleX += (angle_data->gyro_x + angle_data->prev_gyro_x) * dt / 2;
    angle_data->GyroAngleY += (angle_data->gyro_y + angle_data->prev_gyro_y) * dt / 2;
    angle_data->yaw += (angle_data->gyro_z + angle_data->prev_gyro_z) * dt / 2;

    /* 保存当前角速度供下一帧使用 */
    angle_data->prev_gyro_x = angle_data->gyro_x;
    angle_data->prev_gyro_y = angle_data->gyro_y;
    angle_data->prev_gyro_z = angle_data->gyro_z;

    /* 将角度限制在 [-180, 180] 范围内 */
    while (angle_data->GyroAngleX > 180.0)
        angle_data->GyroAngleX -= 360.0;
    while (angle_data->GyroAngleX < -180.0)
        angle_data->GyroAngleX += 360.0;

    while (angle_data->GyroAngleY > 180.0)
        angle_data->GyroAngleY -= 360.0;
    while (angle_data->GyroAngleY < -180.0)
        angle_data->GyroAngleY += 360.0;

    while (angle_data->yaw > 180.0)
        angle_data->yaw -= 360.0;
    while (angle_data->yaw < -180.0)
        angle_data->yaw += 360.0;
}

/**
 * @brief 单轴角度积分计算
 * @param gyro_x 陀螺仪X轴角速度
 * @param dt 采样周期
 * @retval 积分后的角度
 */
double IMU_Angle_single(double gyro_x, double dt)
{
    static double angle_data = 0.0;
    static double prev_gyro_x = 0.0;
    static uint8_t initialized = 0;

    /* 首次调用时初始化 */
    if (!initialized)
    {
        prev_gyro_x = gyro_x;
        initialized = 1;
        return 0.0;
    }

    /* 梯形积分 */
    angle_data += (gyro_x + prev_gyro_x) * dt / 2;

    /* 保存当前值 */
    prev_gyro_x = gyro_x;

    /* 将角度限制在 [-180, 180] 范围内 */
    while (angle_data > 180.0)
        angle_data -= 360.0;
    while (angle_data < -180.0)
        angle_data += 360.0;

    return angle_data;
}

/**
 * @brief 初始化PI控制器
 * @param pi PI控制器结构体指针
 * @param Kp 比例系数
 * @param Ki 积分系数
 * @param max_integral 积分限幅
 */
void PI_Controller_Init(PI_Controller_t *pi, double Kp, double Ki, double max_integral)
{
    pi->Kp = Kp;
    pi->Ki = Ki;
    pi->max_integral = max_integral;
    pi->integral_x = 0.0;
    pi->integral_y = 0.0;
    pi->integral_z = 0.0;
    pi->bias_correction_x = 0.0;
    pi->bias_correction_y = 0.0;
    pi->bias_correction_z = 0.0;
}

/**
 * @brief 更新PI控制器
 * @param pi PI控制器结构体指针
 * @param gyro_x 陀螺仪X轴角速度
 * @param gyro_y 陀螺仪Y轴角速度
 * @param gyro_z 陀螺仪Z轴角速度
 * @param reference 参考值(通常为0)
 */
void PI_Controller_Update(PI_Controller_t *pi, double gyro_x, double gyro_y, double gyro_z, double reference)
{
    /* 计算误差 */
    double error_x = reference - gyro_x;
    double error_y = reference - gyro_y;
    double error_z = reference - gyro_z;

    /* 积分项更新 */
    pi->integral_x += error_x * pi->Ki;
    pi->integral_y += error_y * pi->Ki;
    pi->integral_z += error_z * pi->Ki;

    /* 积分限幅 */
    if (pi->integral_x > pi->max_integral)
        pi->integral_x = pi->max_integral;
    else if (pi->integral_x < -pi->max_integral)
        pi->integral_x = -pi->max_integral;

    if (pi->integral_y > pi->max_integral)
        pi->integral_y = pi->max_integral;
    else if (pi->integral_y < -pi->max_integral)
        pi->integral_y = -pi->max_integral;

    if (pi->integral_z > pi->max_integral)
        pi->integral_z = pi->max_integral;
    else if (pi->integral_z < -pi->max_integral)
        pi->integral_z = -pi->max_integral;

    /* PI输出 */
    pi->bias_correction_x = error_x * pi->Kp + pi->integral_x;
    pi->bias_correction_y = error_y * pi->Kp + pi->integral_y;
    pi->bias_correction_z = error_z * pi->Kp + pi->integral_z;
}

/**
 * @brief 重置PI控制器状态
 * @param pi PI控制器结构体指针
 */
void PI_Controller_Reset(PI_Controller_t *pi)
{
    pi->integral_x = 0.0;
    pi->integral_y = 0.0;
    pi->integral_z = 0.0;
    pi->bias_correction_x = 0.0;
    pi->bias_correction_y = 0.0;
    pi->bias_correction_z = 0.0;
}

/**
 * @brief 初始化姿态数据结构体
 * @param data 姿态数据指针
 */
void IMU_AData_Init(IMU_AData_t *data)
{
    /* 清零所有字段 */
    data->acc_x = 0.0;
    data->acc_y = 0.0;
    data->acc_z = 0.0;
    data->gyro_x = 0.0;
    data->gyro_y = 0.0;
    data->gyro_z = 0.0;
    data->prev_gyro_x = 0.0;
    data->prev_gyro_y = 0.0;
    data->prev_gyro_z = 0.0;
    data->roll = 0.0;
    data->pitch = 0.0;
    data->yaw = 0.0;
    data->KalmanAngleX = 0.0;
    data->KalmanAngleY = 0.0;
    data->GyroAngleX = 0.0;
    data->GyroAngleY = 0.0;
}

/**
 * @brief 零偏补偿函数
 * @param lpf 低通滤波器结构体指针
 * @param pi PI控制器结构体指针
 * @param angle_data 姿态数据指针
 */
void IMU_Compensate_Bias(LPF_Bias_t *lpf, PI_Controller_t *pi, IMU_AData_t *angle_data)
{
    /* 更新低通滤波零偏估计 */
    LPF_Bias_Update(lpf, angle_data->gyro_x, angle_data->gyro_y, angle_data->gyro_z);

    /* PI控制器更新(可选) */
    /* PI_Controller_Update(pi, lpf->bias_x, lpf->bias_y, lpf->bias_z, 0.0); */

    /* 补偿零偏 */
    angle_data->gyro_x -= (lpf->fixed_bias_x + lpf->bias_x);
    angle_data->gyro_y -= (lpf->fixed_bias_y + lpf->bias_y);
    angle_data->gyro_z -= (lpf->fixed_bias_z + lpf->bias_z);
}

/**
 * @brief 使用加速度计修正陀螺仪积分角度
 * @param angle_data 姿态数据指针
 * @param alpha 混合系数
 */
void IMU_Correct_Gyro_Angle(IMU_AData_t *angle_data, double alpha)
{
    /* 从加速度计计算横滚角和俯仰角 */
    double roll_sqrt = sqrt(angle_data->acc_x * angle_data->acc_x + angle_data->acc_z * angle_data->acc_z);
    double acc_roll = 0.0;
    if (roll_sqrt != 0.0)
    {
        acc_roll = atan(angle_data->acc_y / roll_sqrt) * RAD_TO_DEG;
    }
    double acc_pitch = atan2(-angle_data->acc_x, angle_data->acc_z) * RAD_TO_DEG;

    /* 融合陀螺仪角度和加速度计角度 */
    angle_data->GyroAngleX = alpha * angle_data->GyroAngleX + (1.0 - alpha) * acc_roll;
    angle_data->GyroAngleY = alpha * angle_data->GyroAngleY + (1.0 - alpha) * acc_pitch;
}

/**
 * @brief 重置角度数据
 * @param angle_data 姿态数据指针
 */
void IMU_Reset_Angle(IMU_AData_t *angle_data)
{
    /* 清零角度 */
    angle_data->GyroAngleX = 0.0;
    angle_data->GyroAngleY = 0.0;
    angle_data->yaw = 0.0;

    /* 同步上一帧角速度 */
    angle_data->prev_gyro_x = angle_data->gyro_x;
    angle_data->prev_gyro_y = angle_data->gyro_y;
    angle_data->prev_gyro_z = angle_data->gyro_z;
}

/**
 * @brief 静态校准陀螺仪零偏
 * @param imu_instance IMU实例指针
 * @param IMU_Reg_Seq 寄存器配置序列
 * @param RegSeq_Len 配置序列长度
 * @param gyro_data 原始数据指针
 * @param lpf 低通滤波器结构体指针
 * @param sample_count 采样次数
 */
void IMU_Calibrate_Gyro(const IMU_Instance_t *imu_instance, const IMU_RegCfg *IMU_Reg_Seq, uint16_t RegSeq_Len, IMU_DData_t *gyro_data, LPF_Bias_t *lpf, uint16_t sample_count)
{
    double sum_gyro_x = 0.0;
    double sum_gyro_y = 0.0;
    double sum_gyro_z = 0.0;
    IMU_AData_t temp_data;
    IMU_AData_Init(&temp_data);
    IMU_StatusTypeDef status;

    printf("Gyro calibration started. Please keep the IMU stationary...\r\n");

    /* 采集样本并累加 */
    for (uint16_t i = 0; i < sample_count; i++)
    {
        status = imu_instance->IMU_Get_GyroAccData(imu_instance, IMU_Reg_Seq, RegSeq_Len, gyro_data);
        if (status != IMU_OK)
        {
            printf("Gyro calibration error: failed to get gyro data\r\n");
            return;
        }

        /* 转换为物理量 */
        status = imu_instance->IMU_EX_AccGyroData(imu_instance, gyro_data, &temp_data);
        if (status != IMU_OK)
        {
            printf("Gyro calibration error: failed to convert gyro data\r\n");
            return;
        }

        /* 累加 */
        sum_gyro_x += temp_data.gyro_x;
        sum_gyro_y += temp_data.gyro_y;
        sum_gyro_z += temp_data.gyro_z;

        /* 延时 */
        HAL_Delay(10);
    }

    /* 计算平均值作为零偏 */
    lpf->fixed_bias_x = sum_gyro_x / sample_count;
    lpf->fixed_bias_y = sum_gyro_y / sample_count;
    lpf->fixed_bias_z = sum_gyro_z / sample_count;

    printf("Gyro calibration completed.\r\n");
    printf("Bias X: %f, Y: %f, Z: %f\r\n", lpf->fixed_bias_x, lpf->fixed_bias_y, lpf->fixed_bias_z);
}

/**
 * @brief 初始化高通滤波器零偏估计模块
 * @param hpf 高通滤波器结构体指针
 * @param cutoff_freq 截止频率
 * @param sample_freq 采样频率
 */
void HPF_Bias_Init(HPF_Bias_t *hpf, double cutoff_freq, double sample_freq)
{
    /* 计算高通滤波器系数 */
    double tau = 1.0 / (2.0 * PI * cutoff_freq);
    double dt = 1.0 / sample_freq;
    hpf->alpha = tau / (tau + dt);

    /* 初始化状态 */
    hpf->prev_input = 0.0;
    hpf->prev_output = 0.0;

    /* 初始化零偏 */
    hpf->bias = 0.0;

    /* 标记未初始化 */
    hpf->is_initialized = 0;
}

/**
 * @brief 更新高通滤波器零偏估计
 * @param hpf 高通滤波器结构体指针
 * @param input 输入信号
 * @retval 估计的零偏
 */
double HPF_Bias_Update(HPF_Bias_t *hpf, double input)
{
    /* 首次调用初始化 */
    if (!hpf->is_initialized)
    {
        hpf->prev_input = input;
        hpf->prev_output = 0.0;
        hpf->is_initialized = 1;
        hpf->bias = 0.0;
        return hpf->bias;
    }

    /* 高通滤波: y(n) = alpha * y(n-1) + alpha * (x(n) - x(n-1)) */
    double output = hpf->alpha * hpf->prev_output + hpf->alpha * (input - hpf->prev_input);

    /* 更新状态 */
    hpf->prev_input = input;
    hpf->prev_output = output;

    /* 零偏 = 原始信号 - 高通输出 (即低频分量) */
    hpf->bias = input - output;

    return hpf->bias;
}

/**
 * @brief 重置高通滤波器状态
 * @param hpf 高通滤波器结构体指针
 */
void HPF_Bias_Reset(HPF_Bias_t *hpf)
{
    /* 清零状态 */
    hpf->prev_input = 0.0;
    hpf->prev_output = 0.0;

    /* 清零零偏 */
    hpf->bias = 0.0;

    /* 标记未初始化 */
    hpf->is_initialized = 0;
}

/**
 * @brief 使用高通滤波器补偿零偏
 * @param hpf 高通滤波器结构体指针
 * @param input 输入信号
 * @retval 估计的零偏
 */
double IMU_Compensate_Bias_HPF(HPF_Bias_t *hpf, double input)
{
    /* 更新高通滤波器并获取零偏估计 */
    double bias = HPF_Bias_Update(hpf, input);

    return bias;
}
