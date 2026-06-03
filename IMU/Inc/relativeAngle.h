/**
 * @file relativeAngle.h
 * @brief 相对变化角计算模块头文件
 * @details 该模块使用泄漏积分器计算陀螺仪的相对变化角，
 *          用于描述最近一段时间内的角度变化趋势。
 *
 * 核心算法：
 * - 使用泄漏积分器代替传统无限积分
 * - 角速度归零后，变化角自然回归到零
 * - 支持预测角输出，补偿系统延迟
 *
 * 应用场景：
 * - 短时运动趋势检测
 * - 稳定控制中的前馈补偿
 * - 运动方向预判
 *
 * @note 输出变化角有幅度限制，防止异常值
 */

#ifndef __RELATIVE_ANGLE_H__
#define __RELATIVE_ANGLE_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /*============================================================================*/
    /*                        结构体定义                                           */
    /*============================================================================*/

    /**
     * @brief 相对角度配置结构体
     * @details 定义角度计算的各项参数
     */
    typedef struct
    {
        float angle_limit_x;    /* X轴变化角输出限幅，单位deg */
        float angle_limit_y;    /* Y轴变化角输出限幅，单位deg */
        float return_tau_sec;   /* 变化角回零时间常数，单位sec
                                 * @note 角速度归零后，变化角按此时间常数指数衰减回零 */
        float predict_time_sec; /* 预测角对应的前视时间，单位sec
                                 * @note 用于补偿采样、计算和执行链路延迟 */
    } RelativeAngleConfig_t;

    /**
     * @brief 相对角度输出结构体
     * @details 存储计算后的角度输出
     */
    typedef struct
    {
        float angle_x;      /* 当前实时变化角X轴，单位deg */
        float angle_y;      /* 当前实时变化角Y轴，单位deg */
        float angle_pred_x; /* 预测变化角X轴，单位deg
                             * @note 预测角 = 当前角 + 角速度 * 前视时间 */
        float angle_pred_y; /* 预测变化角Y轴，单位deg */
    } RelativeAngleOutput_t;

    /**
     * @brief 相对角度状态结构体
     * @details 存储模块的全部状态变量
     */
    typedef struct
    {
        RelativeAngleConfig_t config; /* 配置参数 */
        float angle_state_x;          /* X轴泄漏积分内部状态 */
        float angle_state_y;          /* Y轴泄漏积分内部状态 */
        RelativeAngleOutput_t output; /* 输出结果 */
        uint8_t is_init;              /* 初始化标志 */
    } RelativeAngleState_t;

    /*============================================================================*/
    /*                        函数声明                                             */
    /*============================================================================*/

    /**
     * @brief 设置默认配置参数
     * @param config 配置结构体指针
     * @note 默认参数：
     *       - 角度限幅: 30度
     *       - 回零时间常数: 0.2秒
     *       - 预测前视时间: 8毫秒
     */
    void RelativeAngle_SetDefaultConfig(RelativeAngleConfig_t *config);

    /**
     * @brief 初始化相对变化角状态机
     * @param state 状态结构体指针
     * @param config 配置参数指针
     * @retval 0成功，-1参数错误或配置无效
     */
    int8_t RelativeAngle_Init(RelativeAngleState_t *state, const RelativeAngleConfig_t *config);

    /**
     * @brief 将变化角状态清零
     * @param state 状态结构体指针
     * @retval 0成功，-1参数错误
     * @note 保留配置参数，仅清零状态变量
     */
    int8_t RelativeAngle_Reset(RelativeAngleState_t *state);

    /**
     * @brief 用补偿后的角速度更新实时变化角和预测变化角
     * @param state 状态结构体指针
     * @param gyro_x_deg_s X轴角速度，单位deg/s
     * @param gyro_y_deg_s Y轴角速度，单位deg/s
     * @param dt 采样周期，单位秒
     * @retval 0成功，-1参数错误或未初始化
     * @note 算法公式：
     *       - 泄漏系数: leak = tau / (tau + dt)
     *       - 状态更新: angle = leak * angle + gyro * dt
     *       - 输出限幅: output = clamp(angle, -limit, +limit)
     *       - 预测角: pred = output + gyro * predict_time
     */
    int8_t RelativeAngle_Update(RelativeAngleState_t *state, float gyro_x_deg_s, float gyro_y_deg_s, float dt);

    /**
     * @brief 读取当前输出
     * @param state 状态结构体指针
     * @param output 输出结构体指针
     * @retval 0成功，-1参数错误或未初始化
     */
    int8_t RelativeAngle_GetOutput(const RelativeAngleState_t *state, RelativeAngleOutput_t *output);

#ifdef __cplusplus
}
#endif

#endif /* __RELATIVE_ANGLE_H__ */
