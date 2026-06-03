/**
 * @file gyroStartupCalib.c
 * @brief 陀螺仪启动静止校准模块
 * @details 该模块用于在系统启动时检测静止状态并估计陀螺仪零偏。
 *
 * 功能说明:
 * - 在启动阶段采集陀螺仪静止样本
 * - 使用Welford算法在线计算均值和方差
 * - 检测运动并自动重置累计
 * - 输出零偏估计值和噪声标准差
 *
 * 使用场景:
 * - 系统上电后静止校准
 * - 为后续零漂补偿提供初始零偏和噪声参数
 *
 * @note 需要在IMU静止状态下进行校准以获得准确结果
 */

#include "gyroStartupCalib.h"

#include <stddef.h>
#include <string.h>

/** @brief 默认目标样本数 */
#define GYRO_STARTUP_CALIB_DEFAULT_SAMPLES (300U)

/**
 * @brief 计算绝对值
 * @param value 输入值
 * @retval 绝对值
 */
static float GyroStartupCalib_Abs(float value)
{
    return (value >= 0.0f) ? value : -value;
}

/**
 * @brief 计算两个值中的较大值
 * @param a 第一个值
 * @param b 第二个值
 * @retval 较大的值
 */
static float GyroStartupCalib_Max(float a, float b)
{
    return (a > b) ? a : b;
}

/**
 * @brief 计算平方根(牛顿迭代法)
 * @param value 输入值，必须非负
 * @retval 平方根，若输入为负则返回0
 * @note 使用8次迭代，精度足够嵌入式应用
 */
static float GyroStartupCalib_Sqrt(float value)
{
    float x;
    uint8_t i;

    if (value <= 0.0f)
    {
        return 0.0f;
    }

    x = (value > 1.0f) ? value : 1.0f;
    for (i = 0U; i < 8U; i++)
    {
        x = 0.5f * (x + value / x);
    }
    return x;
}

/**
 * @brief 使用Welford算法更新方差计算
 * @param count 样本计数器指针
 * @param mean 均值指针
 * @param m2 二阶中心矩指针
 * @param sample 新样本值
 * @note Welford算法是一种数值稳定的在线方差计算方法，
 *       避免了传统方法中先求均值再求方差的两轮计算
 */
static void GyroStartupCalib_UpdateVariance(uint32_t *count, float *mean, float *m2, float sample)
{
    float delta;
    float delta2;

    *count = *count + 1U;
    delta = sample - *mean;
    *mean += delta / (float)(*count);
    delta2 = sample - *mean;
    *m2 += delta * delta2;
}

/**
 * @brief 设置默认配置参数
 * @param config 配置结构体指针
 * @note 默认参数说明:
 *       - 目标样本数: 300(约3秒@100Hz)
 *       - 最大角速度: 3.0 deg/s
 *       - 最大变化量: 1.5 deg/s
 *       - 最大零偏: 20.0 deg/s
 */
void GyroStartupCalib_SetDefaultConfig(GyroStartupCalibConfig_t *config)
{
    if (config == NULL)
    {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->sample_target = GYRO_STARTUP_CALIB_DEFAULT_SAMPLES;
    config->max_abs_gyro = 3.0f;
    config->max_abs_delta = 1.5f;
    config->max_abs_bias = 20.0f;
    config->min_noise_std = 0.005f;
    config->reset_on_motion = 1U;
}

/**
 * @brief 初始化陀螺仪启动校准模块
 * @param calib 校准结构体指针
 * @param config 配置参数指针
 * @retval 0成功，-1参数错误
 */
int8_t GyroStartupCalib_Init(GyroStartupCalib_t *calib, const GyroStartupCalibConfig_t *config)
{
    if (calib == NULL || config == NULL || config->sample_target == 0U)
    {
        return -1;
    }

    memset(calib, 0, sizeof(*calib));
    calib->config = *config;
    calib->is_init = 1U;
    return 0;
}

/**
 * @brief 重置校准状态
 * @param calib 校准结构体指针
 * @retval 0成功，-1参数错误或未初始化
 * @note 清零所有累计统计量，保留配置参数
 */
int8_t GyroStartupCalib_Reset(GyroStartupCalib_t *calib)
{
    GyroStartupCalibConfig_t config;

    if (calib == NULL || calib->is_init == 0U)
    {
        return -1;
    }

    config = calib->config;
    memset(calib, 0, sizeof(*calib));
    calib->config = config;
    calib->is_init = 1U;
    return 0;
}

/**
 * @brief 推入一个陀螺仪样本
 * @param calib 校准结构体指针
 * @param gyro_deg_s 陀螺仪角速度，单位deg/s
 * @retval 0正常接受，1检测到运动并重置，-1参数错误
 * @note 当角速度超过阈值或相邻样本变化过大时判定为运动
 */
int8_t GyroStartupCalib_PushSample(GyroStartupCalib_t *calib, float gyro_deg_s)
{
    if (calib == NULL || calib->is_init == 0U)
    {
        return -1;
    }

    if (GyroStartupCalib_Abs(gyro_deg_s) > calib->config.max_abs_gyro)
    {
        if (calib->config.reset_on_motion != 0U)
        {
            (void)GyroStartupCalib_Reset(calib);
        }
        return 1;
    }

    if (calib->has_prev != 0U &&
        GyroStartupCalib_Abs(gyro_deg_s - calib->prev_sample) > calib->config.max_abs_delta)
    {
        if (calib->config.reset_on_motion != 0U)
        {
            (void)GyroStartupCalib_Reset(calib);
        }
        return 1;
    }

    GyroStartupCalib_UpdateVariance(&calib->sample_count,
                                    &calib->mean,
                                    &calib->m2,
                                    gyro_deg_s);

    if (calib->has_prev != 0U)
    {
        GyroStartupCalib_UpdateVariance(&calib->delta_count,
                                        &calib->delta_mean,
                                        &calib->delta_m2,
                                        gyro_deg_s - calib->prev_sample);
    }

    calib->prev_sample = gyro_deg_s;
    calib->has_prev = 1U;

    return 0;
}

/**
 * @brief 检查校准是否就绪
 * @param calib 校准结构体指针
 * @retval 1就绪，0未就绪
 */
uint8_t GyroStartupCalib_IsReady(const GyroStartupCalib_t *calib)
{
    if (calib == NULL || calib->is_init == 0U)
    {
        return 0U;
    }

    return (calib->sample_count >= calib->config.sample_target) ? 1U : 0U;
}

/**
 * @brief 获取校准结果
 * @param calib 校准结构体指针
 * @param result 结果输出指针
 * @retval 0成功，-1参数错误
 * @note 输出包括零偏均值、噪声标准差和运动噪声标准差
 */
int8_t GyroStartupCalib_GetResult(const GyroStartupCalib_t *calib, GyroStartupCalibResult_t *result)
{
    float gyro_var = 0.0f;
    float delta_var = 0.0f;

    if (calib == NULL || result == NULL || calib->is_init == 0U)
    {
        return -1;
    }

    memset(result, 0, sizeof(*result));
    result->bias_mean = calib->mean;
    result->sample_count = calib->sample_count;

    if (calib->sample_count > 1U)
    {
        gyro_var = calib->m2 / (float)(calib->sample_count - 1U);
    }
    if (calib->delta_count > 1U)
    {
        delta_var = calib->delta_m2 / (float)(calib->delta_count - 1U);
    }

    result->gyro_noise_std = GyroStartupCalib_Max(GyroStartupCalib_Sqrt(gyro_var),
                                                  calib->config.min_noise_std);
    result->motion_noise_std = GyroStartupCalib_Max(GyroStartupCalib_Sqrt(delta_var),
                                                    calib->config.min_noise_std);

    if (GyroStartupCalib_IsReady(calib) != 0U &&
        GyroStartupCalib_Abs(result->bias_mean) <= calib->config.max_abs_bias)
    {
        result->valid = 1U;
    }

    return 0;
}

/**
 * @brief 将校准结果应用到零漂配置画像
 * @param result 校准结果指针
 * @param profile 零漂画像指针
 * @retval 0成功，-1参数错误或结果无效
 * @note 将噪声标准差填入画像，用于后续静止阈值自动缩放
 */
int8_t GyroStartupCalibResult_ApplyToProfile(const GyroStartupCalibResult_t *result,
                                             ZeroDriftProfile_t *profile)
{
    if (result == NULL || profile == NULL || result->valid == 0U)
    {
        return -1;
    }

    profile->gyro_noise_std = result->gyro_noise_std;
    profile->motion_noise_std = result->motion_noise_std;
    return 0;
}
