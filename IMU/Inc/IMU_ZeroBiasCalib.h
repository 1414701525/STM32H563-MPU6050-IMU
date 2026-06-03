#ifndef __IMU_ZERO_BIAS_CALIB_H__
#define __IMU_ZERO_BIAS_CALIB_H__

#include <stdint.h>
#include "IMU_struct.h"

#ifdef __cplusplus
extern "C"
{
#endif

typedef enum
{
    ZERO_BIAS_STATE_MOVING = 0,
    ZERO_BIAS_STATE_QUASI_STATIONARY,
    ZERO_BIAS_STATE_STATIONARY,
} ZeroBiasState_t;

typedef struct
{
    float acc_threshold;
    uint32_t stationary_duration;
    uint16_t acc_window_size;

    float acc_quasi_threshold;
    uint32_t quasi_stationary_duration;

    uint16_t gyro_window_size;
    float acc_hysteresis;
    uint32_t status_update_interval;
} ZeroBiasCalibConfig_t;

typedef struct
{
    ZeroBiasState_t state;
    uint32_t state_timestamp;
    uint32_t stationary_timer;
    uint32_t quasi_stationary_timer;
    uint8_t gyro_window_full;
    uint16_t gyro_buffer_init_count;

    float *acc_buffer;
    float *gyro_buffer_x;
    float *gyro_buffer_y;
    float *gyro_buffer_z;

    uint16_t acc_buffer_idx;
    uint16_t gyro_buffer_idx;

    float bias_x;
    float bias_y;
    float bias_z;

    float acc_buffer_sum;
    float acc_buffer_sum_sq;
    float gyro_buffer_x_sum;
    float gyro_buffer_y_sum;
    float gyro_buffer_z_sum;

    ZeroBiasCalibConfig_t config;
    uint32_t calibration_count;
    uint32_t last_status_update;
} ZeroBiasCalib_t;

IMU_StatusTypeDef ZeroBiasCalib_Init(ZeroBiasCalib_t *calib, const ZeroBiasCalibConfig_t *config);
IMU_StatusTypeDef ZeroBiasCalib_Update(ZeroBiasCalib_t *calib, float acc_x, float acc_y, float acc_z, float gyro_x, float gyro_y, float gyro_z);
IMU_StatusTypeDef ZeroBiasCalib_GetBias(ZeroBiasCalib_t *calib, float *bias_x, float *bias_y, float *bias_z);
ZeroBiasState_t ZeroBiasCalib_GetState(ZeroBiasCalib_t *calib);
IMU_StatusTypeDef ZeroBiasCalib_Reset(ZeroBiasCalib_t *calib);
IMU_StatusTypeDef ZeroBiasCalib_DeInit(ZeroBiasCalib_t *calib);

#ifdef __cplusplus
}
#endif

#endif /* __IMU_ZERO_BIAS_CALIB_H__ */
