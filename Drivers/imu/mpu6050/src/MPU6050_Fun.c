#include "MPU6050_Fun.h"

#include "../../../IMU/Inc/IMU_HAL.h"
#include "MPU6050_reg.h"

const IMU_RegCfg MPU6050_InitSeq[] = {
    {
        // Reset
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_PWR_MGMT_1,
        .data_8bit = 0X80,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },

    {
        // close sleep
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_PWR_MGMT_1,
        .data_8bit = 0X00,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // set +-2000 dps
        .W_R = IMU_OP_WRITEBit,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_GYRO_CONFIG,
        .bit_value = MPU6050_GYRO_FS_500,
        .bit_length = MPU6050_GCONFIG_FS_SEL_LENGTH,
        .bit_offset = MPU6050_GCONFIG_FS_SEL_BIT,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },

    {
        // set +- 2g
        .W_R = IMU_OP_WRITEBit,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_ACCEL_CONFIG,
        .bit_offset = MPU6050_ACONFIG_AFS_SEL_BIT,
        .bit_length = MPU6050_ACONFIG_AFS_SEL_LENGTH,
        .bit_value = MPU6050_ACCEL_FS_2,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },

    {
        // set Sample Rate
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_SMPLRT_DIV,
        .data_8bit = 0x09, // 1000Hz / (1 + 9) = 100Hz
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // set LPF
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_CONFIG,
        .data_8bit = 0x04, // 20Hz LPF
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },

    {
        // close INT
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_INT_ENABLE,
        .data_8bit = 0X00,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },

    {
        // Close IIC Master mode
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_USER_CTRL,
        .data_8bit = 0X00,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // Close FIFO
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_FIFO_EN,
        .data_8bit = 0X00,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // Configure INT pin
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_INT_PIN_CFG,
        .data_8bit = 0X80, // INT active low
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },

    {
        // WHO I AM
        .W_R = IMU_OP_READ,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_WHO_AM_I,
        .data_8bit = MPU6050_DEFAULT_ADDRESS,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },

    {
        // Set clock source to X gyro
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_PWR_MGMT_1,
        .data_8bit = 0X01,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // Enable all axes
        .W_R = IMU_OP_WRITE,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_PWR_MGMT_2,
        .data_8bit = 0X00,
        .IMU_Reg_name = "",
        .EndianType = IMU_Reg_BigEndian,
    },

};

const IMU_RegCfg MPU6050_GyroAccDataSeq[] = {
    {
        // PWR
        .W_R = IMU_OP_READ,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_GYRO_XOUT_H,
        .IMU_Reg_name = IMU_GYROX_DEF,
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // PWR
        .W_R = IMU_OP_READ,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_GYRO_YOUT_H,
        .IMU_Reg_name = IMU_GYROY_DEF,
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // PWR
        .W_R = IMU_OP_READ,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_GYRO_ZOUT_H,
        .IMU_Reg_name = IMU_GYROZ_DEF,
        .EndianType = IMU_Reg_BigEndian,
    },

    {
        // PWR
        .W_R = IMU_OP_READ,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_ACCEL_XOUT_H,
        .IMU_Reg_name = IMU_ACCX_DEF,
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // PWR
        .W_R = IMU_OP_READ,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_ACCEL_YOUT_H,
        .IMU_Reg_name = IMU_ACCY_DEF,
        .EndianType = IMU_Reg_BigEndian,
    },
    {
        // PWR
        .W_R = IMU_OP_READ,
        .imu_RegWidth = IMU_Reg_8BIT,
        .addr_8bit = MPU6050_RA_ACCEL_ZOUT_H,
        .IMU_Reg_name = IMU_ACCZ_DEF,
        .EndianType = IMU_Reg_BigEndian,
    },

};

IMU_StatusTypeDef MPU6050_GetGyroAccConfig(const IMU_RegCfg **config_out, uint16_t *cnt)
{
    *config_out = MPU6050_GyroAccDataSeq;
    *cnt = sizeof(MPU6050_GyroAccDataSeq) / sizeof(IMU_RegCfg);
    return IMU_OK;
}

IMU_StatusTypeDef MPU6050_GetInitConfig(const IMU_RegCfg **config_out, uint16_t *cnt)
{
    *config_out = MPU6050_InitSeq;
    *cnt = sizeof(MPU6050_InitSeq) / sizeof(IMU_RegCfg);
    return IMU_OK;
}

IMU_StatusTypeDef MPU6050_Set_Rate(const IMU_Instance_t *imu_instance, uint16_t sample_rate)
{
    if (sample_rate > 1000)
        sample_rate = 1000;
    if (sample_rate < 4)
        sample_rate = 4;
    uint8_t data = 1000 / sample_rate - 1;
    IMU_StatusTypeDef status = imu_instance->IMU_Write(imu_instance, MPU6050_RA_SMPLRT_DIV, &data, 1);
    if (status != IMU_OK)
    {
        return IMU_ERROR;
    }

    uint8_t LPF_data = 0;
    uint8_t lpf = (data / 2);
    if (lpf >= 188)
        LPF_data = 1;
    else if (lpf >= 98)
        LPF_data = 2;
    else if (lpf >= 42)
        LPF_data = 3;
    else if (lpf >= 20)
        LPF_data = 4;
    else if (lpf >= 10)
        LPF_data = 5;
    else
        LPF_data = 6;
    status = imu_instance->IMU_Write(imu_instance, MPU6050_RA_CONFIG, &LPF_data, 1);
    return status;
}
