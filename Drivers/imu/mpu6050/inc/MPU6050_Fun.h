#ifndef __MPU6050_FUN_H__
#define __MPU6050_FUN_H__

#include "../../../IMU/Inc/IMU_HAL.h"
#include <stdio.h>

#ifdef __cplusplus
extern "C"
{
#endif

    IMU_StatusTypeDef MPU6050_GetInitConfig(const IMU_RegCfg **config_out, uint16_t *cnt);
    IMU_StatusTypeDef MPU6050_GetGyroAccConfig(const IMU_RegCfg **config_out, uint16_t *cnt);
    IMU_StatusTypeDef MPU6050_Set_Rate(const IMU_Instance_t *imu_instance, uint16_t sample_rate);

#ifdef __cplusplus
}
#endif

#endif /*__MPU6050_FUN_H__ */
