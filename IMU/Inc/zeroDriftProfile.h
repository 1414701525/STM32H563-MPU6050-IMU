/**
 * @file zeroDriftProfile.h
 * @brief 零漂补偿画像配置模块头文件
 * @details 该模块提供高层画像参数到底层算法参数的自动转换。
 *
 * 设计理念：
 * - 画像参数使用物理意义明确的时间常数(tau)，便于理解和调参
 * - 底层算法使用无单位的滤波系数(alpha)，便于计算
 * - 通过本模块进行自动转换，提高可维护性
 * - 采样率变化后，算法行为保持一致
 *
 * 功能说明：
 * - 时间常数(tau)到低通系数(alpha)的自动换算
 * - 噪声画像到静止阈值的自动缩放
 * - 统一管理零漂补偿的各项参数
 *
 * @note 可与gyroStartupCalib配合使用，将启动校准获得的噪声参数填入画像
 */

#ifndef __ZERO_DRIFT_PROFILE_H__
#define __ZERO_DRIFT_PROFILE_H__

#include <stdint.h>

#include "doubleIntegral.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /*============================================================================*/
    /*                        结构体定义                                           */
    /*============================================================================*/

    /**
     * @brief 零漂补偿画像结构体
     * @details 使用物理意义明确的参数描述零漂补偿行为
     */
    typedef struct
    {
        float dt;                    /* 采样周期，单位sec */
        float out_lp_tau_sec;        /* 输出低通时间常数，单位sec
                                      * @note 较小值响应快，较大值更平滑 */
        float det_lp_tau_sec;        /* 检测低通时间常数，单位sec
                                      * @note 用于稳健观测，通常比输出支路大 */
        float hp_tau_sec;            /* 检测高通时间常数，单位sec
                                      * @note 用于提取运动分量 */
        float motion_energy_tau_sec; /* motion_energy平滑时间常数，单位sec */
        float static_conf_tau_sec;   /* static_conf平滑时间常数，单位sec */
        float residual_slow_tau_sec; /* residual_slow平滑时间常数，单位sec
                                      * @note 最慢的路径，用于跟踪低频零偏证据 */

        float gyro_noise_std;   /* 静止原始角速度噪声标准差，单位deg/s
                                 * @note 用于静止阈值自动缩放 */
        float motion_noise_std; /* 静止运动度量噪声标准差，单位deg/s */

        float stationary_gyro_k;   /* 静止角速度阈值系数
                                    * @note threshold = k * gyro_noise_std */
        float stationary_motion_k; /* 静止运动阈值系数
                                    * @note threshold = k * motion_noise_std */

        float stationary_gyro_min;   /* 静止角速度阈值最小值，单位deg/s
                                      * @note 防止噪声过小时阈值过小 */
        float stationary_motion_min; /* 静止运动度量阈值最小值 */
    } ZeroDriftProfile_t;

    /*============================================================================*/
    /*                        函数声明                                             */
    /*============================================================================*/

    /**
     * @brief 时间常数转更新型alpha系数
     * @param tau_sec 时间常数，单位秒
     * @param dt_sec 采样周期，单位秒
     * @retval 低通滤波更新系数alpha
     * @note 公式: alpha = dt / (tau + dt)
     *       用于一阶低通滤波器: y += alpha * (x - y)
     */
    float ZeroDriftProfile_TauToUpdateAlpha(float tau_sec, float dt_sec);

    /**
     * @brief 时间常数转保持型系数
     * @param tau_sec 时间常数，单位秒
     * @param dt_sec 采样周期，单位秒
     * @retval 保持型系数retain
     * @note 公式: retain = tau / (tau + dt)
     *       用于泄漏积分器: y = retain * y + (1 - retain) * x
     */
    float ZeroDriftProfile_TauToRetain(float tau_sec, float dt_sec);

    /**
     * @brief 设置默认画像参数
     * @param profile 画像结构体指针
     */
    void ZeroDriftProfile_SetDefault(ZeroDriftProfile_t *profile);

    /**
     * @brief 设置OIS(光学防抖)预设参数
     * @param profile 画像结构体指针
     * @param dt_sec 采样周期，单位秒
     * @details 仅使用物理量表达的预设值，轴特定值可由调用方覆盖
     */
    void ZeroDriftProfile_SetOisPreset(ZeroDriftProfile_t *profile, float dt_sec);

    /**
     * @brief 填充噪声画像参数
     * @param profile 画像结构体指针
     * @param gyro_noise_std 陀螺仪噪声标准差，单位deg/s
     * @param motion_noise_std 运动度量噪声标准差，单位deg/s
     * @details 噪声参数用于驱动静止阈值的自动缩放
     */
    void ZeroDriftProfile_SetNoisePicture(ZeroDriftProfile_t *profile,
                                          float gyro_noise_std,
                                          float motion_noise_std);

    /**
     * @brief 将高层画像参数转换为底层配置系数
     * @param config 零漂补偿配置输出指针
     * @param profile 画像参数输入指针
     * @retval 0成功，-1参数错误
     * @note 完成以下转换：
     *       1. 时间常数 -> 滤波系数
     *       2. 噪声标准差 -> 静止阈值(自动缩放)
     *       3. 应用最小值保护
     */
    int8_t ZeroDriftProfile_Apply(ZeroDriftConfig_t *config, const ZeroDriftProfile_t *profile);

#ifdef __cplusplus
}
#endif

#endif /* __ZERO_DRIFT_PROFILE_H__ */
