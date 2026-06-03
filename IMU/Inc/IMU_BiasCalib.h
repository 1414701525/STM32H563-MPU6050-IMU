#ifndef __IMU_BIAS_CALIB_H__
#define __IMU_BIAS_CALIB_H__

#include <stdint.h>
#include "IMU_struct.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /**
     * @brief
     */
    typedef struct
    {
        float gyro_noise_thresh;    // /s/?
        float bias_update_max_step; // /s?
        float bias_drift_max_rate;  // ?s/ms
        float adaptive_gain_k;      // ?~1?
        float adaptive_gain_alpha;  // ?0?
        uint16_t gyro_window_size;  // comment
        uint16_t acc_window_size;   // comment
    } ZeroBiasCalibConfig_t;

    /**
     * @brief
     */
    typedef struct
    {
        ZeroBiasCalibConfig_t config;

        // ?
        float bias_x;
        float bias_y;
        float bias_z;
        float last_bias_x; // ?
        float last_bias_y;
        float last_bias_z;

        // /
        float *gyro_buffer_x;
        float *gyro_buffer_y;
        float *gyro_buffer_z;
        float *acc_mag_buffer; // ?
        uint16_t gyro_buffer_idx;
        uint16_t acc_buffer_idx;

        // ?
        float gyro_x_sum;
        float gyro_y_sum;
        float gyro_z_sum;
        float gyro_x_sq_sum;
        float gyro_y_sq_sum;
        float gyro_z_sq_sum;
        float acc_mag_sum;
        float acc_mag_sq_sum;

        // comment
        uint32_t update_count;
        uint32_t last_update_time;
        uint8_t buffer_init_done; // comment
    } ZeroBiasCalib_t;

    /**
     * @brief
     * @param calib
     * @param config
     * @param gyro_x_buf
     * @param gyro_y_buf
     * @param gyro_z_buf
     * @param acc_mag_buf
     * @retval
     */
    IMU_StatusTypeDef ZeroBiasCalib_Init(ZeroBiasCalib_t *calib, const ZeroBiasCalibConfig_t *config,
                                         float *gyro_x_buf, float *gyro_y_buf, float *gyro_z_buf, float *acc_mag_buf);

    /**
     * @brief
     * @param calib
     * @param acc_x
     * @param acc_y
     * @param acc_z
     * @param gyro_x
     * @param gyro_y
     * @param gyro_z
     * @retval
     */
    IMU_StatusTypeDef ZeroBiasCalib_Update(ZeroBiasCalib_t *calib, float acc_x, float acc_y, float acc_z,
                                           float gyro_x, float gyro_y, float gyro_z);

    /**
     * @brief
     * @param calib
     * @param bias_x
     * @param bias_y
     * @param bias_z
     * @retval
     */
    IMU_StatusTypeDef ZeroBiasCalib_GetBias(ZeroBiasCalib_t *calib, float *bias_x, float *bias_y, float *bias_z);

    /**
     * @brief
     * @param calib
     * @retval
     */
    IMU_StatusTypeDef ZeroBiasCalib_Reset(ZeroBiasCalib_t *calib);

    /**
     * @brief
     * @param calib
     * @retval
     */
    IMU_StatusTypeDef ZeroBiasCalib_DeInit(ZeroBiasCalib_t *calib);

#ifdef __cplusplus
}
#endif

#endif /* __IMU_BIAS_CALIB_H__ */
