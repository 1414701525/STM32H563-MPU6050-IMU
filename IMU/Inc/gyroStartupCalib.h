/**
 * @file gyroStartupCalib.h
 * @brief 陀螺仪启动静止校准模块头文件
 * @details 该模块用于在系统启动时检测静止状态并估计陀螺仪零偏。
 *
 * 功能说明：
 * - 在启动阶段采集陀螺仪静止样本
 * - 使用Welford算法在线计算均值和方差
 * - 检测运动并自动重置累计
 * - 输出零偏估计值和噪声标准差
 *
 * 使用场景：
 * - 系统上电后静止校准
 * - 为后续零漂补偿提供初始零偏和噪声参数
 *
 * @note 需要在IMU静止状态下进行校准以获得准确结果
 */

#ifndef __GYRO_STARTUP_CALIB_H__
#define __GYRO_STARTUP_CALIB_H__

#include <stddef.h>
#include <stdint.h>

#include "zeroDriftProfile.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /*============================================================================*/
    /*                        结构体定义                                           */
    /*============================================================================*/

    /**
     * @brief 启动校准配置结构体
     * @details 定义校准过程的各种参数阈值
     */
    typedef struct
    {
        uint32_t sample_target;  /* 目标静止样本数，达到此数量后校准完成 */
        float max_abs_gyro;      /* 启动静止阶段允许的最大角速度，单位deg/s */
        float max_abs_delta;     /* 相邻样本允许的最大变化量，单位deg/s */
        float max_abs_bias;      /* 最终bias允许的绝对值上限，单位deg/s */
        float min_noise_std;     /* 输出噪声标准差下限，防止除零或过小 */
        uint8_t reset_on_motion; /* 检测到运动时是否自动重置累计：1重置，0不重置 */
    } GyroStartupCalibConfig_t;

    /**
     * @brief 启动校准结果结构体
     * @details 存储校准完成后的输出数据
     */
    typedef struct
    {
        float bias_mean;        /* 启动静止估计出的bias，单位deg/s */
        float gyro_noise_std;   /* 原始角速度噪声标准差，单位deg/s */
        float motion_noise_std; /* 相邻样本变化标准差，可用于motion阈值，单位deg/s */
        uint32_t sample_count;  /* 实际采集的样本数 */
        uint8_t valid;          /* 结果有效标志：1有效，0无效 */
    } GyroStartupCalibResult_t;

    /**
     * @brief 启动校准状态结构体
     * @details 存储校准过程中的所有状态变量
     */
    typedef struct
    {
        GyroStartupCalibConfig_t config; /* 配置参数 */

        uint32_t sample_count; /* 当前累计样本数 */
        float mean;            /* 当前均值估计 */
        float m2;              /* Welford算法二阶中心矩 */

        uint32_t delta_count; /* 相邻变化量样本数 */
        float delta_mean;     /* 相邻变化量均值 */
        float delta_m2;       /* 相邻变化量二阶中心矩 */

        float prev_sample; /* 上一帧样本值 */
        uint8_t has_prev;  /* 是否有上一帧数据 */
        uint8_t is_init;   /* 初始化标志 */
    } GyroStartupCalib_t;

    /*============================================================================*/
    /*                        函数声明                                             */
    /*============================================================================*/

    /**
     * @brief 设置默认配置参数
     * @param config 配置结构体指针
     * @note 默认参数：目标样本300，最大角速度3deg/s，最大变化1.5deg/s
     */
    void GyroStartupCalib_SetDefaultConfig(GyroStartupCalibConfig_t *config);

    /**
     * @brief 初始化陀螺仪启动校准模块
     * @param calib 校准结构体指针
     * @param config 配置参数指针
     * @retval 0成功，-1参数错误
     */
    int8_t GyroStartupCalib_Init(GyroStartupCalib_t *calib, const GyroStartupCalibConfig_t *config);

    /**
     * @brief 重置校准状态
     * @param calib 校准结构体指针
     * @retval 0成功，-1参数错误或未初始化
     * @note 清零所有累计统计量，保留配置参数
     */
    int8_t GyroStartupCalib_Reset(GyroStartupCalib_t *calib);

    /**
     * @brief 推入一个陀螺仪样本
     * @param calib 校准结构体指针
     * @param gyro_deg_s 陀螺仪角速度，单位deg/s
     * @retval 0正常接受，1检测到运动并重置，-1参数错误
     * @note 当角速度超过阈值或相邻样本变化过大时判定为运动
     */
    int8_t GyroStartupCalib_PushSample(GyroStartupCalib_t *calib, float gyro_deg_s);

    /**
     * @brief 检查校准是否就绪
     * @param calib 校准结构体指针
     * @retval 1就绪，0未就绪
     */
    uint8_t GyroStartupCalib_IsReady(const GyroStartupCalib_t *calib);

    /**
     * @brief 获取校准结果
     * @param calib 校准结构体指针
     * @param result 结果输出指针
     * @retval 0成功，-1参数错误
     */
    int8_t GyroStartupCalib_GetResult(const GyroStartupCalib_t *calib, GyroStartupCalibResult_t *result);

    /**
     * @brief 将启动自校准结果回填到高层profile
     * @param result 校准结果指针
     * @param profile 零漂画像指针
     * @retval 0成功，-1参数错误或结果无效
     * @note 将噪声标准差填入画像，供静止阈值自动缩放使用
     */
    int8_t GyroStartupCalibResult_ApplyToProfile(const GyroStartupCalibResult_t *result,
                                                 ZeroDriftProfile_t *profile);

#ifdef __cplusplus
}
#endif

#endif /* __GYRO_STARTUP_CALIB_H__ */
